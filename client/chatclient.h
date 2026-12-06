#ifndef CHATCLIENT_H
#define CHATCLIENT_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

class HeartbeatThread;

/*
 * 客户端网络层：套接字、登录握手、心跳、断线重连都封在这里，
 * 界面只连接信号，不直接碰 QTcpSocket。
 */
class ChatClient : public QObject
{
    Q_OBJECT

public:
    explicit ChatClient(QObject *parent = nullptr);
    ~ChatClient() override;

    void connectToServer(const QString &host, quint16 port, const QString &name);
    void disconnectFromServer();
    void sendChat(const QString &text);
    void sendPrivate(const QString &to, const QString &text);

    bool isConnected() const;
    bool isLoggedIn() const { return m_loggedIn; }
    QString userName() const { return m_userName; }

signals:
    void stateChanged(const QString &text, bool connected);
    void systemMessage(const QString &text);
    void chatMessage(const QString &from, const QString &text, const QString &time);
    void privateMessage(const QString &from, const QString &to, const QString &text,
                        const QString &time);
    void userListChanged(const QStringList &names);
    void errorMessage(const QString &text);
    void loginRejected(const QString &reason);
    void reconnecting(int attempt, int total);
    void reconnectFailed();

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError error);
    void onHeartbeat();
    void onRetryTimeout();

private:
    void openSocket();
    void sendFrame(const QJsonObject &message);
    void handleFrame(const QByteArray &frame);
    void stopHeartbeat();
    void scheduleRetry();

    QTcpSocket m_socket;
    HeartbeatThread *m_heartbeat;
    QTimer m_retryTimer;

    QByteArray m_buffer;
    QElapsedTimer m_lastReceive;

    QString m_host;
    quint16 m_port = 0;
    QString m_userName;

    bool m_loggedIn = false;
    bool m_manualClose = false;
    int m_retryLeft = 0;
    int m_retryTotal = 0;
};

#endif // CHATCLIENT_H
