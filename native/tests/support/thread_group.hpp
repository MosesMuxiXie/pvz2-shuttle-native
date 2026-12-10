// The one start-up protocol shared by tests that run work concurrently.
//
// A failure to create a thread, to copy a task, or inside a worker must not strand the
// threads that were already started: the caller gets a diagnostic, the cancellation
// flag flips, and every created thread is joined before the call returns. Production
// code never depends on this header; it exists so the tests exercise one protocol
// instead of copies.
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace shuttle::test {

struct ConcurrentRunResult {
    bool ok{true};
    std::string diagnostic;
};

// The cancellation flag is owned by the runner and passed to every task, so a
// waiting worker can leave instead of blocking on a partner that never arrives.
using ConcurrentTask = std::function<void(const std::atomic<bool>& cancelled)>;
using ThreadFactory = std::function<std::thread(std::function<void()>)>;


// A start line shared by the workers of one run: nobody enters its task before every
// expected worker has arrived. Cancellation wakes the waiters, so a start-up failure
// never leaves a partner blocked until a timeout.
class StartGate {
public:
    explicit StartGate(std::size_t expected) : expected_(expected) {}

    // Returns true when the run may proceed.
    bool arriveAndWait(const std::atomic<bool>& cancelled) {
        std::unique_lock lock(mutex_);
        if (++arrived_ == expected_) {
            open_ = true;
            ready_.notify_all();
        } else {
            ready_.wait(lock, [&] { return open_ || cancelled.load(); });
        }
        return open_ && !cancelled.load();
    }

    void release() {
        {
            const std::lock_guard lock(mutex_);
            open_ = true;
        }
        ready_.notify_all();
    }

private:
    std::mutex mutex_;
    std::condition_variable ready_;
    std::size_t expected_{};
    std::size_t arrived_{};
    bool open_{};
};

inline std::thread defaultThreadFactory(std::function<void()> body) {
    return std::thread(std::move(body));
}

inline ConcurrentRunResult runConcurrent(std::span<const ConcurrentTask> tasks,
                                         const ThreadFactory& factory = defaultThreadFactory,
                                         StartGate* startGate = nullptr) {
    ConcurrentRunResult result;
    std::atomic<bool> cancelled{false};
    std::mutex failureGuard;
    auto recordFailure = [&](const std::string& message) {
        const std::lock_guard lock(failureGuard);
        if (result.ok) {
            result.ok = false;
            result.diagnostic = message;
        }
        cancelled.store(true);
        if (startGate != nullptr) {
            startGate->release();
        }
    };
    std::vector<std::thread> started;
    started.reserve(tasks.size());
    for (const auto& task : tasks) {
        try {
            // The copy lives inside the try: a throwing copy is a start-up failure like
            // any other, not an exception escaping the runner.
            ConcurrentTask shared = task;
            started.push_back(factory([shared = std::move(shared), &cancelled, &recordFailure, startGate]() mutable {
                try {
                    if (startGate != nullptr && !startGate->arriveAndWait(cancelled)) {
                        return;
                    }
                    shared(cancelled);
                } catch (const std::exception& failure) {
                    // A worker failure cancels its partners and is reported; letting it
                    // escape would call std::terminate on this thread.
                    recordFailure(failure.what());
                } catch (...) {
                    recordFailure("worker threw a non-standard exception");
                }
            }));
        } catch (const std::exception& failure) {
            recordFailure(failure.what());
            break;
        }
    }
    for (auto& worker : started) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    return result;
}

}  // namespace shuttle::test
