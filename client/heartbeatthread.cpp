#include "heartbeatthread.h"

namespace {
const int kIntervalMs = 3000;
}

HeartbeatThread::HeartbeatThread(QObject *parent)
    : QThread(parent)
    , m_stop(false)
{
}

HeartbeatThread::~HeartbeatThread()
{
    stop();
}

void HeartbeatThread::stop()
{
    m_stop.store(true);
    if (!wait(2000))
        terminate();
}

void HeartbeatThread::run()
{
    // 用 100 毫秒的小片睡眠，stop() 之后最多等一小片就能退出
    while (!m_stop.load()) {
        for (int i = 0; i < kIntervalMs / 100 && !m_stop.load(); ++i)
            msleep(100);
        if (m_stop.load())
            break;
        emit tick(); // 跨线程发射，接收方为队列连接
    }
}
