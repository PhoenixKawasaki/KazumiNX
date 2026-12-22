#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace kazumi {

// Small persistent background worker pool (3 threads: safe on Nintendo Switch /
// libnx, avoids pthread_detach ENOSYS, and prevents one slow/timed-out network
// call or Detail AutoSearch worker.join() from starving UI navigation, Trending,
// or episode playback resolution).
class TaskWorker {
public:
    static TaskWorker& instance() {
        static TaskWorker w;
        return w;
    }

    void post(std::function<void()> task, bool background = false) {
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (stopping_) return;
            if (!started_) {
                started_ = true;
                constexpr size_t kWorkerThreads = 3;
                threads_.reserve(kWorkerThreads);
                for (size_t i = 0; i < kWorkerThreads; ++i) {
                    threads_.emplace_back(&TaskWorker::loop, this);
                }
            }
            (background ? background_ : queue_).push(std::move(task));
        }
        cv_.notify_one();
    }

    // Long-running network loops can poll this between attempts so closing the
    // app does not sit through every remaining timeout/candidate.
    bool isStopping() const { return stopping_.load(); }

    void shutdown() {
        {
            std::lock_guard<std::mutex> lk(mu_);
            stopping_ = true;
            // No callback has a consumer after the UI closes. Drop pending work
            // (including slow searches) so closing the app does not wait for
            // queued network timeouts; currently running tasks are still joined.
            while (!queue_.empty()) queue_.pop();
            while (!background_.empty()) background_.pop();
        }
        cv_.notify_all();
        for (auto& t : threads_) {
            if (t.joinable()) t.join();
        }
        threads_.clear();
    }

private:
    TaskWorker() = default;
    ~TaskWorker() { shutdown(); }

    void loop() {
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lk(mu_);
                cv_.wait(lk, [this]() { return stopping_ || !queue_.empty() || !background_.empty(); });
                if (stopping_ && queue_.empty()) return;
                auto& pending = queue_.empty() ? background_ : queue_;
                task = std::move(pending.front());
                pending.pop();
            }
            if (task) task();
        }
    }

    std::mutex mu_;
    std::condition_variable cv_;
    std::queue<std::function<void()>> queue_;
    std::queue<std::function<void()>> background_;
    std::vector<std::thread> threads_;
    bool started_ = false;
    std::atomic<bool> stopping_{false};
};

}  // namespace kazumi
