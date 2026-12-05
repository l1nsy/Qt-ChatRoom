#ifndef CLIENTWORKER_H
#define CLIENTWORKER_H

#include <QByteArray>
#include <QJsonObject>
#include <QMutex>
#include <QQueue>
#include <QRunnable>
#include <QSemaphore>
#include <QString>

#include <atomic>

class ClientRegistry;
class QTcpSocket;

/*
 * 一个客户端连接对应一个 ClientWorker，由 QThreadPool 取线程执行 run()。
 *
 * 线程约定：
 *   1. QTcpSocket 在 run() 内部创建，整个生命周期只属于本工作线程；
 *   2. 其它线程要给这个客户端发数据，只能调用 post() 投递到出站队列；
 *   3. 出站队列用 QMutex 保护，用 QSemaphore 限制长度，防止慢客户端堆积内存。
 */
class ClientWorker : public QRunnable
{
public:
    ClientWorker(qintptr descriptor, ClientRegistry *registry);
    ~ClientWorker() override;

    void run() override;

    // 任意线程调用：把一条消息排到该客户端的发送队列
    void post(const QJsonObject &message);

    // 请求工作线程退出（服务器关闭或被判定为慢客户端）
    void requestStop();

    QString userName() const { return m_userName; }
    QString peer() const { return m_peer; }

private:
    void readAvailable(QTcpSocket *socket, QByteArray *buffer);
    void handleFrame(const QByteArray &frame);
    void handleLogin(const QJsonObject &object);
    void handleChat(const QJsonObject &object);
    void handlePrivate(const QJsonObject &object);
    void flushOutbound(QTcpSocket *socket);

    qintptr m_descriptor;
    QString m_peer;
    ClientRegistry *m_registry;

    QMutex m_outMutex;
    QQueue<QByteArray> m_outbound;
    QSemaphore m_room; // 出站队列剩余容量
    std::atomic<bool> m_stop;

    QString m_userName;
    bool m_loggedIn = false;
    bool m_quitReceived = false;
};

#endif // CLIENTWORKER_H
