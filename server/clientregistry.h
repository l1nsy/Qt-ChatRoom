#ifndef CLIENTREGISTRY_H
#define CLIENTREGISTRY_H

#include <QHash>
#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QStringList>

class ClientWorker;

/*
 * 在线客户端登记表。
 *
 * 所有工作线程都会访问这张表（登录、退出、广播），因此内部用一把 QMutex
 * 保护全部数据；工作线程只能通过这里的成员函数访问共享状态，不直接互相调用。
 */
class ClientRegistry : public QObject
{
    Q_OBJECT

public:
    explicit ClientRegistry(QObject *parent = nullptr);
    ~ClientRegistry() override;

    // 连接刚接入、尚未登录
    void addPending(ClientWorker *worker);
    void removePending(ClientWorker *worker);

    // 登录成功后登记昵称；昵称重复时返回 false 并给出原因
    bool login(ClientWorker *worker, const QString &name, QString *reason = nullptr);

    // 连接结束，返回被摘掉的昵称（未登录则为空）
    QString logout(ClientWorker *worker);

    QStringList userNames() const;
    QList<ClientWorker *> workers() const;
    int connectionCount() const;
    bool isOnline(const QString &name) const;

    // 广播给全部已登录客户端，except 用于排除自己
    void broadcast(const QJsonObject &message, ClientWorker *except = nullptr);
    void broadcastSystem(const QString &text);

    // 定向投递给某个昵称
    bool sendTo(const QString &name, const QJsonObject &message);

    // 服务器关闭时通知所有工作线程退出
    void requestStopAll();

    // 写日志（带当前线程标识），界面线程通过 logMessage 收到
    void log(const QString &text);

signals:
    void logMessage(const QString &text);
    void userListChanged(const QStringList &names);
    void connectionCountChanged(int count);

private:
    QStringList userNamesLocked() const;

    mutable QMutex m_mutex;
    QHash<QString, ClientWorker *> m_online; // 昵称 -> 工作线程
    QSet<ClientWorker *> m_pending;          // 已接入未登录
};

#endif // CLIENTREGISTRY_H
