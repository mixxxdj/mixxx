#include <gtest/gtest.h>

#include <QThread>
#include <atomic>
#include <memory>
#include <vector>

#include "engine/engineworker.h"
#include "engine/engineworkerscheduler.h"

namespace {

constexpr int kDummyWorkerCount = 10000;
constexpr int kWaitTimeoutMs = 3000;

class SelfWakingWorker : public EngineWorker {
  public:
    SelfWakingWorker(EngineWorkerScheduler* pScheduler, std::atomic<int>* pResult)
            : m_pScheduler(pScheduler),
              m_pResult(pResult) {
    }

    void run() override {
        if (!m_semaRun.tryAcquire(1, kWaitTimeoutMs)) {
            m_pResult->store(-1);
            return;
        }

        // Request the next wake while the scheduler thread is still iterating
        // over the dummy workers after waking this worker.
        workReady();
        m_pScheduler->runWorkers();

        if (!m_semaRun.tryAcquire(1, kWaitTimeoutMs)) {
            m_pResult->store(-1);
            return;
        }
        m_pResult->store(1);
    }

  private:
    EngineWorkerScheduler* m_pScheduler;
    std::atomic<int>* m_pResult;
};

} // namespace

TEST(EngineWorkerSchedulerTest, WakeRequestedWhileSchedulerIsAwakeIsNotLost) {
    std::atomic<int> result{0};
    auto pScheduler = std::make_unique<EngineWorkerScheduler>();
    auto pWorker = std::make_unique<SelfWakingWorker>(pScheduler.get(), &result);
    pWorker->setScheduler(pScheduler.get());

    std::vector<std::unique_ptr<EngineWorker>> dummyWorkers;
    dummyWorkers.reserve(kDummyWorkerCount);
    for (int i = 0; i < kDummyWorkerCount; ++i) {
        dummyWorkers.emplace_back(std::make_unique<EngineWorker>());
        dummyWorkers.back()->setScheduler(pScheduler.get());
    }

    pScheduler->start();
    QThread::msleep(20);
    pWorker->start();
    pWorker->workReady();
    pScheduler->runWorkers();

    for (int i = 0; i < kWaitTimeoutMs / 10 && result.load() == 0; ++i) {
        QThread::msleep(10);
    }
    pWorker->wait();
    pScheduler.reset();

    EXPECT_EQ(1, result.load());
}
