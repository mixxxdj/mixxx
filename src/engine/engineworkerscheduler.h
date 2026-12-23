#pragma once

#include <QMutex>
#include <QSemaphore>
#include <QThread>
#include <atomic>
#include <vector>

class EngineWorker;

class EngineWorkerScheduler : public QThread {
    Q_OBJECT
  public:
    EngineWorkerScheduler(QObject* pParent = nullptr);
    ~EngineWorkerScheduler() override;

    void addWorker(EngineWorker* pWorker);
    void runWorkers();
    void workerReady();

  protected:
    void run() override;

  private:
    // Indicates whether workerReady has been called since the last time
    // runWorkers was run. This should only be touched from the engine callback.
    std::atomic<bool> m_bWakeScheduler;

    // Counting semaphore, so a wakeup cannot be lost if runWorkers() runs
    // before the scheduler thread enters its wait.
    QSemaphore m_semaWake;

    // mutex protects m_workers and m_bQuit
    QMutex m_mutex;
    // containing pointers are non-owning
    std::vector<EngineWorker*> m_workers;
    std::atomic<bool> m_bQuit;
};
