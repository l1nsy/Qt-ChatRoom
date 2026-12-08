#include "chatclient.h"

#include "heartbeatthread.h"
#include "protocol.h"

#include <QJsonArray>

namespace {
const int kHeartbeatTimeoutMs = 9000; // 三个心跳周期没有数据就认为连接失效
const int kRetryIntervalMs = 2000;
const int kRetryTimes = 3;
} // namespace

ChatClient::ChatClient(QObject *parent)
    : QObject(parent)
    , m_heartbeat(new HeartbeatThread(this))
{
    connect(&m_socket, &QTcpSocket::connected, this, &ChatClient::onConnected);
    connect(&m_socket, &QTcpSocket::disconnected, this, &ChatClient::onDisconnected);
    connect(&m_socket, &QTcpSocket::readyRead, this, &ChatClient::onReadyRead);
    connect(&m_socket, &QAbstractSocket::errorOccurred, this, &ChatClient::onSocketError);

    // 心跳线程的信号跨线程发送，Qt 自动改用队列连接，槽在界面线程执行
    connect(m_heartbeat, &HeartbeatThread::tick, this, &ChatClient::onHeartbeat);

    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, &ChatClient::onRetryTimeout);
}

ChatClient::~ChatClient()
{
    m_manualClose = true;
    m_retryTimer.stop();
    stopHeartbeat();
    m_socket.abort();
}

void ChatClient::connectToServer(const QString &host, quint16 port, const QString &name)
{
    m_host = host;
    m_port = port;
    m_userName = name;
    m_manualClose = false;
    m_retryLeft = 0; // 手动连接时先不重试，连上以后再断线才重连
    openSocket();
}

void ChatClient::openSocket()
{
    m_buffer.clear();
    m_loggedIn = false;
    if (m_socket.state() != QAbstractSocket::UnconnectedState)
        m_socket.abort();

    emit stateChanged(QStringLiteral("正在连接 %1:%2 …").arg(m_host).arg(m_port), false);
    m_socket.connectToHost(m_host, m_port);
}

void ChatClient::disconnectFromServer()
{
    m_manualClose = true;
    m_retryTimer.stop();
    stopHeartbeat();

    if (m_socket.state() == QAbstractSocket::ConnectedState) {
        QJsonObject quit;
        quit.insert(QStringLiteral("type"), QStringLiteral("quit"));
        sendFrame(quit); // 先告诉服务器主动退出，服务器日志可以区分主动退出与异常断开
        // disconnectFromHost() 不一定把缓冲里的 quit 发出去，窗口马上关闭时对方就收不到，
        // 这里显式等待一次写出，再做关闭
        m_socket.flush();
        m_socket.waitForBytesWritten(200);
        m_socket.disconnectFromHost();
        m_socket.waitForDisconnected(300);
    } else {
        emit stateChanged(QStringLiteral("未连接"), false);
    }
}

void ChatClient::sendChat(const QString &text)
{
    if (!m_loggedIn) {
        emit errorMessage(QStringLiteral("尚未登录，消息未发送"));
        return;
    }
    QJsonObject message;
    message.insert(QStringLiteral("type"), protocol::msg::Chat);
    message.insert(QStringLiteral("text"), text);
    sendFrame(message);
}

void ChatClient::sendPrivate(const QString &to, const QString &text)
{
    if (!m_loggedIn) {
        emit errorMessage(QStringLiteral("尚未登录，消息未发送"));
        return;
    }
    QJsonObject message;
    message.insert(QStringLiteral("type"), protocol::msg::Private);
    message.insert(QStringLiteral("to"), to);
    message.insert(QStringLiteral("text"), text);
    sendFrame(message);
}

bool ChatClient::isConnected() const
{
    return m_socket.state() == QAbstractSocket::ConnectedState;
}

void ChatClient::sendFrame(const QJsonObject &message)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    m_socket.write(protocol::encode(message));
}

void ChatClient::onConnected()
{
    m_loggedIn = false;
    m_lastReceive.start();

    QJsonObject login;
    login.insert(QStringLiteral("type"), protocol::msg::Login);
    login.insert(QStringLiteral("name"), m_userName);
    sendFrame(login);

    emit stateChanged(QStringLiteral("已连接，正在登录…"), true);

    if (!m_heartbeat->isRunning())
        m_heartbeat->start();
}

void ChatClient::onReadyRead()
{
    m_lastReceive.restart(); // 收到任何数据都说明链路正常
    m_buffer.append(m_socket.readAll());

    QByteArray frame;
    int result = 0;
    while ((result = protocol::takeFrame(&m_buffer, &frame)) == 1)
        handleFrame(frame);

    if (result < 0) {
        emit errorMessage(QStringLiteral("服务器返回的报文超过长度限制，已丢弃"));
    }
}

void ChatClient::handleFrame(const QByteArray &frame)
{
    QJsonObject object;
    QString error;
    if (!protocol::decode(frame, &object, &error)) {
        emit errorMessage(QStringLiteral("无法解析服务器报文：%1").arg(error));
        return;
    }

    const QString type = object.value(QStringLiteral("type")).toString();

    if (type == protocol::msg::LoginAck) {
        if (!object.value(QStringLiteral("ok")).toBool()) {
            const QString reason = object.value(QStringLiteral("reason")).toString();
            m_manualClose = true;
            stopHeartbeat();
            emit loginRejected(reason);
            m_socket.disconnectFromHost();
            return;
        }
        m_loggedIn = true;
        // 只有在真正进入聊天室之后才允许自动重连，避免服务器反复拒绝时无限循环
        m_retryLeft = kRetryTimes;
        QStringList users;
        const QJsonArray array = object.value(QStringLiteral("users")).toArray();
        for (const auto &item : array)
            users.append(item.toString());
        emit userListChanged(users);
        emit stateChanged(QStringLiteral("在线（%1）").arg(m_userName), true);
    } else if (type == protocol::msg::Chat) {
        emit chatMessage(object.value(QStringLiteral("from")).toString(),
                         object.value(QStringLiteral("text")).toString(),
                         object.value(QStringLiteral("time")).toString());
    } else if (type == protocol::msg::Private) {
        emit privateMessage(object.value(QStringLiteral("from")).toString(),
                            object.value(QStringLiteral("to")).toString(),
                            object.value(QStringLiteral("text")).toString(),
                            object.value(QStringLiteral("time")).toString());
    } else if (type == protocol::msg::UserList) {
        QStringList users;
        const QJsonArray array = object.value(QStringLiteral("users")).toArray();
        for (const auto &item : array)
            users.append(item.toString());
        emit userListChanged(users);
    } else if (type == protocol::msg::System) {
        emit systemMessage(object.value(QStringLiteral("text")).toString());
    } else if (type == protocol::msg::Error) {
        emit errorMessage(object.value(QStringLiteral("text")).toString());
    }
    // pong 只用于刷新接收时间，不产生界面动作
}

void ChatClient::onDisconnected()
{
    m_loggedIn = false;
    stopHeartbeat();
    emit stateChanged(QStringLiteral("未连接"), false);

    if (m_manualClose) {
        emit systemMessage(QStringLiteral("已断开与服务器的连接"));
        return;
    }

    emit errorMessage(QStringLiteral("与服务器的连接已断开"));
    scheduleRetry();
}

void ChatClient::onSocketError(QAbstractSocket::SocketError error)
{
    QString text;
    switch (error) {
    case QAbstractSocket::ConnectionRefusedError:
        text = QStringLiteral("连接被拒绝：%1:%2 上没有服务器在监听").arg(m_host).arg(m_port);
        break;
    case QAbstractSocket::HostNotFoundError:
        text = QStringLiteral("无法解析服务器地址 %1").arg(m_host);
        break;
    case QAbstractSocket::RemoteHostClosedError:
        text = QStringLiteral("服务器主动关闭了连接");
        break;
    case QAbstractSocket::NetworkError:
        text = QStringLiteral("网络不可达，请检查网络设置");
        break;
    default:
        text = QStringLiteral("连接出错：%1").arg(m_socket.errorString());
        break;
    }
    emit errorMessage(text);

    // 重连过程中失败时不会触发 disconnected，需要在这里排下一次重试，
    // 否则一轮之后就不再尝试
    if (!m_manualClose && !m_loggedIn && m_retryLeft > 0)
        scheduleRetry();
}

void ChatClient::onHeartbeat()
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;

    if (m_lastReceive.elapsed() > kHeartbeatTimeoutMs) {
        emit errorMessage(QStringLiteral("超过 %1 秒没有收到服务器数据，判定连接已失效")
                              .arg(kHeartbeatTimeoutMs / 1000));
        m_socket.abort(); // 断开后会走 onDisconnected，触发重连
        return;
    }

    QJsonObject ping;
    ping.insert(QStringLiteral("type"), protocol::msg::Ping);
    sendFrame(ping);
}

void ChatClient::scheduleRetry()
{
    if (m_retryLeft <= 0) {
        emit systemMessage(QStringLiteral("自动重连失败，请确认服务器状态后手动连接"));
        emit reconnectFailed();
        return;
    }

    --m_retryLeft;
    const int attempt = kRetryTimes - m_retryLeft;
    emit reconnecting(attempt, kRetryTimes);
    m_retryTimer.start(kRetryIntervalMs);
}

void ChatClient::onRetryTimeout()
{
    if (m_manualClose)
        return;
    openSocket();
}

void ChatClient::stopHeartbeat()
{
    if (m_heartbeat->isRunning())
        m_heartbeat->stop();
}
