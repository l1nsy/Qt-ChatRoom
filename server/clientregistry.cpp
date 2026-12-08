#include "clientregistry.h"

#include "clientworker.h"
#include "protocol.h"

#include <QThread>

namespace {
// 日志里带上线程号，便于观察是哪一个工作线程在处理
QString threadTag()
{
    const Qt::HANDLE id = QThread::currentThreadId();
    return QStringLiteral("[线程 %1]").arg(reinterpret_cast<quintptr>(id), 0, 16);
}
} // namespace

ClientRegistry::ClientRegistry(QObject *parent)
    : QObject(parent)
{
}

ClientRegistry::~ClientRegistry() = default;

void ClientRegistry::addPending(ClientWorker *worker)
{
    QMutexLocker locker(&m_mutex);
    m_pending.insert(worker);
    const int count = m_pending.size() + m_online.size();
    locker.unlock();

    emit connectionCountChanged(count);
}

void ClientRegistry::removePending(ClientWorker *worker)
{
    QMutexLocker locker(&m_mutex);
    m_pending.remove(worker);
    const int count = m_pending.size() + m_online.size();
    locker.unlock();

    emit connectionCountChanged(count);
}

bool ClientRegistry::login(ClientWorker *worker, const QString &name, QString *reason)
{
    QStringList names;
    int count = 0;
    {
        QMutexLocker locker(&m_mutex);
        if (m_online.contains(name)) {
            if (reason)
                *reason = QStringLiteral("昵称「%1」已被占用，请更换后重试").arg(name);
            return false;
        }
        m_pending.remove(worker);
        m_online.insert(name, worker);
        names = userNamesLocked();
        count = m_online.size() + m_pending.size();
    }

    // 先更新用户列表，再广播系统消息，保证客户端先拿到新的列表
    emit userListChanged(names);
    emit connectionCountChanged(count);
    broadcast(protocol::makeUserList(names));
    broadcastSystem(QStringLiteral("%1 加入了聊天室").arg(name));
    return true;
}

QString ClientRegistry::logout(ClientWorker *worker)
{
    QString name;
    QStringList names;
    int count = 0;
    {
        QMutexLocker locker(&m_mutex);
        m_pending.remove(worker);
        for (auto it = m_online.begin(); it != m_online.end(); ++it) {
            if (it.value() == worker) {
                name = it.key();
                m_online.erase(it);
                break;
            }
        }
        names = userNamesLocked();
        count = m_online.size() + m_pending.size();
    }

    emit userListChanged(names);
    emit connectionCountChanged(count);

    if (name.isEmpty())
        return name;

    // 退出时也要把最新的用户列表推给其余客户端，否则列表会残留已离开的人
    broadcast(protocol::makeUserList(names));
    broadcastSystem(QStringLiteral("%1 离开了聊天室").arg(name));
    return name;
}

void ClientRegistry::broadcast(const QJsonObject &message, ClientWorker *except)
{
    /*
     * 投递动作必须在持锁期间完成。如果先把指针拷出来再解锁，某个工作线程
     * 可能刚好在这中间退出并被线程池回收，后续的 post() 就会写到已释放的对象上。
     * 锁顺序固定为「登记表锁 → 出站队列锁」，工作线程不会反向获取，因此不会死锁。
     */
    QMutexLocker locker(&m_mutex);
    for (ClientWorker *worker : std::as_const(m_online)) {
        if (worker == except)
            continue;
        worker->post(message);
    }
}

void ClientRegistry::broadcastSystem(const QString &text)
{
    broadcast(protocol::makeSystem(text));
}

bool ClientRegistry::sendTo(const QString &name, const QJsonObject &message)
{
    QMutexLocker locker(&m_mutex); // 同 broadcast，持锁期间投递
    ClientWorker *worker = m_online.value(name, nullptr);
    if (!worker)
        return false;

    worker->post(message);
    return true;
}

void ClientRegistry::requestStopAll()
{
    QMutexLocker locker(&m_mutex);
    for (ClientWorker *worker : std::as_const(m_pending))
        worker->requestStop();
    for (ClientWorker *worker : std::as_const(m_online))
        worker->requestStop();
}

QStringList ClientRegistry::userNames() const
{
    QMutexLocker locker(&m_mutex);
    return userNamesLocked();
}

QStringList ClientRegistry::userNamesLocked() const
{
    QStringList names = m_online.keys();
    names.sort(Qt::CaseInsensitive);
    return names;
}

QList<ClientWorker *> ClientRegistry::workers() const
{
    QMutexLocker locker(&m_mutex);
    QList<ClientWorker *> result = m_online.values();
    const QSet<ClientWorker *> pending = m_pending;
    for (ClientWorker *worker : pending)
        result.append(worker);
    return result;
}

int ClientRegistry::connectionCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_online.size() + m_pending.size();
}

bool ClientRegistry::isOnline(const QString &name) const
{
    QMutexLocker locker(&m_mutex);
    return m_online.contains(name);
}

void ClientRegistry::log(const QString &text)
{
    emit logMessage(QStringLiteral("%1 %2").arg(threadTag(), text));
}
