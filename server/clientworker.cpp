#include "clientworker.h"

#include "clientregistry.h"
#include "protocol.h"

#include <QDebug>
#include <QJsonArray>
#include <QSslSocket>
#include <QTcpSocket>
#include <QThread>

namespace {
// 每连接一个工作线程，套接字只在本线程创建和读写；
// 其它线程发来的消息统一走 post() 投递到出站队列，由本线程在轮询间隙写出。
const char *const kThreadModelNote =
    "socket 绑定到 run() 所在线程，跨线程只传数据不传套接字";

// 出站队列最多缓存多少帧，超出后判定客户端处理不过来
const int kOutQueueLimit = 200;
// 轮询间隔：等待读取数据的最长时间，也是队列写回的最大延迟
const int kPollIntervalMs = 100;
} // namespace

ClientWorker::ClientWorker(qintptr descriptor, ClientRegistry *registry)
    : m_descriptor(descriptor)
    , m_registry(registry)
    , m_room(kOutQueueLimit)
    , m_stop(false)
{
    setAutoDelete(true);
}

ClientWorker::~ClientWorker() = default;

void ClientWorker::requestStop()
{
    m_stop.store(true);
}

void ClientWorker::post(const QJsonObject &message)
{
    const QByteArray frame = protocol::encode(message);

    // 先占队列容量，拿不到就直接断开这个客户端，避免内存无限增长
    if (!m_room.tryAcquire(1, 200)) {
        m_registry->log(QStringLiteral("客户端 %1 发送队列已满，判定为慢客户端并断开连接")
                            .arg(m_peer));
        requestStop();
        return;
    }

    QMutexLocker locker(&m_outMutex);
    m_outbound.enqueue(frame);
}

void ClientWorker::run()
{
    QTcpSocket socket;
    if (!socket.setSocketDescriptor(m_descriptor)) {
        m_registry->removePending(this);
        m_registry->log(QStringLiteral("套接字绑定失败，跳过本次连接"));
        return;
    }

    // 描述符交给 QTcpSocket 之后就可以取到对端地址，连接信息随工作线程一起记录
    m_peer = QStringLiteral("%1:%2")
                 .arg(socket.peerAddress().toString())
                 .arg(socket.peerPort());
    m_registry->addPending(this);
    m_registry->log(QStringLiteral("客户端接入 %1").arg(m_peer));

    QByteArray buffer;
    while (!m_stop.load() && socket.state() == QAbstractSocket::ConnectedState) {
        if (socket.waitForReadyRead(kPollIntervalMs))
            buffer.append(socket.readAll());

        // 一次读取可能带来多个帧，也可能只有半个帧，交给 takeFrame 切分
        QByteArray frame;
        int result = 0;
        while ((result = protocol::takeFrame(&buffer, &frame)) == 1)
            handleFrame(frame);
        if (result < 0) {
            m_registry->log(QStringLiteral("客户端 %1 发来超长报文，已丢弃并断开").arg(m_peer));
            break;
        }

        flushOutbound(&socket);
    }

    // 退出循环前把缓冲区里剩下的帧处理完，避免最后一条消息丢失
    QByteArray frame;
    while (protocol::takeFrame(&buffer, &frame) == 1)
        handleFrame(frame);

    const QString name = m_registry->logout(this);
    if (!name.isEmpty()) {
        m_registry->log(m_quitReceived
                            ? QStringLiteral("%1 正常退出聊天室").arg(name)
                            : QStringLiteral("%1 的连接已断开").arg(name));
    } else {
        m_registry->log(QStringLiteral("未登录连接 %1 断开").arg(m_peer));
    }

    socket.disconnectFromHost();
    if (socket.state() != QAbstractSocket::UnconnectedState)
        socket.abort();
}

void ClientWorker::flushOutbound(QTcpSocket *socket)
{
    QList<QByteArray> pending;
    {
        QMutexLocker locker(&m_outMutex);
        while (!m_outbound.isEmpty())
            pending.append(m_outbound.dequeue());
    }

    for (const QByteArray &frame : std::as_const(pending)) {
        if (socket->write(frame) < 0) {
            m_room.release();
            break;
        }
        m_room.release();
    }
    socket->flush();
}

void ClientWorker::handleFrame(const QByteArray &frame)
{
    QJsonObject object;
    QString error;
    if (!protocol::decode(frame, &object, &error)) {
        m_registry->log(QStringLiteral("来自 %1 的报文解析失败：%2").arg(m_peer, error));
        post(protocol::makeError(QStringLiteral("报文格式错误，应为 JSON 对象")));
        return;
    }

    const QString type = object.value(QStringLiteral("type")).toString();
    if (type == protocol::msg::Login) {
        handleLogin(object);
    } else if (type == protocol::msg::Chat) {
        handleChat(object);
    } else if (type == protocol::msg::Private) {
        handlePrivate(object);
    } else if (type == protocol::msg::Ping) {
        QJsonObject pong;
        pong.insert(QStringLiteral("type"), protocol::msg::Pong);
        post(pong);
    } else if (type == protocol::msg::Pong) {
        // 客户端的心跳回应，服务器侧不需要处理
    } else if (type == QStringLiteral("quit")) {
        m_quitReceived = true;
        m_stop.store(true);
    } else {
        post(protocol::makeError(QStringLiteral("不支持的消息类型：%1").arg(type)));
    }
}

void ClientWorker::handleLogin(const QJsonObject &object)
{
    if (m_loggedIn) {
        post(protocol::makeError(QStringLiteral("该连接已经登录，不能重复登录")));
        return;
    }

    const QString name = object.value(QStringLiteral("name")).toString().trimmed();
    QString reason;
    if (!protocol::isValidName(name, &reason)) {
        post(protocol::makeLoginAck(false, reason, QStringList()));
        m_registry->log(QStringLiteral("来自 %1 的登录请求被拒绝：%2").arg(m_peer, reason));
        return;
    }

    if (!m_registry->login(this, name, &reason)) {
        post(protocol::makeLoginAck(false, reason, QStringList()));
        m_registry->log(QStringLiteral("来自 %1 的登录请求被拒绝：%2").arg(m_peer, reason));
        return;
    }

    m_userName = name;
    m_loggedIn = true;

    // 登录成功先回执，回执里带上当前在线名单，客户端不必等广播
    post(protocol::makeLoginAck(true, QString(), m_registry->userNames()));
    m_registry->log(QStringLiteral("%1 登录成功，来自 %2").arg(name, m_peer));
}

void ClientWorker::handleChat(const QJsonObject &object)
{
    if (!m_loggedIn) {
        post(protocol::makeError(QStringLiteral("请先登录再发送消息")));
        return;
    }

    const QString text = object.value(QStringLiteral("text")).toString().trimmed();
    if (text.isEmpty()) {
        post(protocol::makeError(QStringLiteral("消息内容不能为空")));
        return;
    }
    if (text.size() > protocol::kMaxTextLength) {
        post(protocol::makeError(QStringLiteral("消息不能超过 %1 个字符")
                                     .arg(protocol::kMaxTextLength)));
        return;
    }

    // 广播包含发送者自己：客户端只在收到服务器回传后显示，避免本地回显造成重复
    m_registry->broadcast(protocol::makeChat(m_userName, text));
    m_registry->log(QStringLiteral("%1 广播：%2").arg(m_userName, text.left(60)));
}

void ClientWorker::handlePrivate(const QJsonObject &object)
{
    if (!m_loggedIn) {
        post(protocol::makeError(QStringLiteral("请先登录再发送消息")));
        return;
    }

    const QString to = object.value(QStringLiteral("to")).toString().trimmed();
    const QString text = object.value(QStringLiteral("text")).toString().trimmed();
    if (text.isEmpty() || to.isEmpty()) {
        post(protocol::makeError(QStringLiteral("私聊消息缺少接收人或内容")));
        return;
    }
    if (text.size() > protocol::kMaxTextLength) {
        post(protocol::makeError(QStringLiteral("消息不能超过 %1 个字符")
                                     .arg(protocol::kMaxTextLength)));
        return;
    }
    if (!m_registry->isOnline(to)) {
        post(protocol::makeError(QStringLiteral("用户「%1」已不在线").arg(to)));
        return;
    }

    const QJsonObject message = protocol::makePrivate(m_userName, to, text);
    m_registry->sendTo(to, message);
    post(message); // 发一份给自己，界面上才有对应的记录
    m_registry->log(QStringLiteral("%1 -> %2 私聊：%3").arg(m_userName, to, text.left(60)));
}
