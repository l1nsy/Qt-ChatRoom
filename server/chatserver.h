#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QObject>
#include <QTcpServer>
#include <QThreadPool>

class ClientRegistry;

/*
 * 聊天服务器：只负责监听端口和把新连接交给线程池，
 * 具体的读写、协议解析都在 ClientWorker 里完成。
 */
class ChatServer : public QTcpServer
{
    Q_OBJECT

public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool startServer(quint16 port, const QHostAddress &address, QString *error = nullptr);
    void stopServer();

    ClientRegistry *registry() const { return m_registry; }

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private:
    ClientRegistry *m_registry;
    QThreadPool m_pool;
};

#endif // CHATSERVER_H
