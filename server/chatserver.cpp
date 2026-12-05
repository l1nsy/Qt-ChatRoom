#include "chatserver.h"

#include "clientregistry.h"
#include "clientworker.h"

#include <QThread>

ChatServer::ChatServer(QObject *parent)
    : QTcpServer(parent)
    , m_registry(new ClientRegistry(this))
{
    // 线程池上限取 CPU 核数的两倍，留出余量；空闲线程 30 秒后自动回收
    const int cores = QThread::idealThreadCount();
    m_pool.setMaxThreadCount(qMax(4, cores * 2));
    m_pool.setExpiryTimeout(30000);
}

ChatServer::~ChatServer()
{
    stopServer();
}

bool ChatServer::startServer(quint16 port, const QHostAddress &address, QString *error)
{
    if (isListening()) {
        if (error)
            *error = QStringLiteral("服务器已经在监听");
        return false;
    }

    if (!listen(address, port)) {
        if (error)
            *error = QStringLiteral("在 %1:%2 上监听失败：%3")
                         .arg(address.toString())
                         .arg(port)
                         .arg(errorString());
        return false;
    }

    m_registry->log(QStringLiteral("服务器开始监听 %1:%2，线程池上限 %3")
                        .arg(address.toString())
                        .arg(port)
                        .arg(m_pool.maxThreadCount()));
    return true;
}

void ChatServer::stopServer()
{
    if (!isListening())
        return;

    close(); // 先停止接受新连接

    m_registry->log(QStringLiteral("服务器停止监听，正在断开全部客户端"));
    m_registry->broadcastSystem(QStringLiteral("服务器已关闭，连接即将断开"));
    // 给工作线程留一个轮询周期把上面这条消息写出去，再通知它们退出
    QThread::msleep(120);

    m_registry->requestStopAll();
    m_pool.waitForDone(3000);
    m_registry->log(QStringLiteral("全部工作线程已回收"));
}

void ChatServer::incomingConnection(qintptr socketDescriptor)
{
    // 不在主线程创建 QTcpSocket，只把描述符交给工作线程，
    // 这样每个连接从建立到销毁都只被一个线程使用
    auto *worker = new ClientWorker(socketDescriptor, m_registry);
    m_pool.start(worker);
}
