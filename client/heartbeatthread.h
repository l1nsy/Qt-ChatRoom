#ifndef HEARTBEATTHREAD_H
#define HEARTBEATTHREAD_H

#include <QThread>

#include <atomic>

/*
 * 心跳线程：每 3 秒发出一次 tick，槽函数在界面线程执行。
 * 放在独立线程里的原因是界面线程即使被对话框或重绘占住，心跳节拍也不会被拖慢，
 * 超时判断才有意义。
 */
class HeartbeatThread : public QThread
{
    Q_OBJECT

public:
    explicit HeartbeatThread(QObject *parent = nullptr);
    ~HeartbeatThread() override;

    void stop();

signals:
    void tick();

protected:
    void run() override;

private:
    std::atomic<bool> m_stop;
};

#endif // HEARTBEATTHREAD_H
