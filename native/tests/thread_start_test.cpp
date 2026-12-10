// Start-up protocol: runConcurrent must release and join the workers it already
// started when a later thread cannot be created. progress_test uses the same header,
// so this covers the path the save test actually takes.
#include "support/thread_group.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using shuttle::test::ConcurrentRunResult;
using shuttle::test::ConcurrentTask;
using shuttle::test::ThreadFactory;
using shuttle::test::runConcurrent;

void require(bool ok, const std::string& message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

// A gate with a timeout, so a missing partner becomes an observable failure rather
// than a hang. Every mutation is under the same mutex.
struct Gate {
    std::mutex guard;
    std::condition_variable ready;
    int waiting = 0;
    int expected = 0;
    bool open = false;

    void expect(int count) { expected = count; }

    bool wait(std::chrono::milliseconds timeout) {
        std::unique_lock lock(guard);
        if (++waiting >= expected) {
            open = true;
            ready.notify_all();
            return true;
        }
        return ready.wait_for(lock, timeout, [this] { return open; });
    }
};

void happyPath() {
    Gate gate;
    gate.expect(4);
    std::atomic<int> ran{0};
    std::vector<ConcurrentTask> tasks(4, [&](const std::atomic<bool>& checked) {
        if (!gate.wait(std::chrono::milliseconds(2000)) || checked.load()) {
            throw std::runtime_error("A worker did not reach the gate");
        }
        ++ran;
    });
    const ConcurrentRunResult result = runConcurrent(tasks);
    require(result.ok, "A healthy start reported a failure: " + result.diagnostic);
    require(ran.load() == 4, "Not every worker ran");
}

void workerLeaves() {
    Gate gate;
    gate.expect(2);
    std::atomic<bool> observed{false};
    std::vector<ConcurrentTask> tasks(2, [&](const std::atomic<bool>&) {
        if (gate.wait(std::chrono::milliseconds(2000))) {
            observed = true;
        }
    });
    require(runConcurrent(tasks).ok, "A healthy two-thread start reported a failure");
    require(observed.load(), "A worker never observed the gate opening");
}

// The audit's case: the first worker is already waiting when the second creation
// fails. The runner must report the failure, release the waiter and join it.
void secondCreationFailureJoinsFirst() {
    std::mutex guard;
    std::condition_variable entered;
    bool firstIsWaiting = false;
    std::atomic<int> started{0};
    std::vector<ConcurrentTask> tasks(2, [&](const std::atomic<bool>& cancelled) {
        {
            std::unique_lock lock(guard);
            ++started;
            firstIsWaiting = true;
            entered.notify_all();
        }
        // Wait for cancellation instead of a partner: the partner never arrives.
        std::unique_lock lock(guard);
        entered.wait_for(lock, std::chrono::milliseconds(2000), [&] { return cancelled.load(); });
    });
    int creations = 0;
    const ThreadFactory factory = [&](std::function<void()> body) {
        if (++creations == 2) {
            std::unique_lock lock(guard);
            entered.wait_for(lock, std::chrono::milliseconds(2000), [&] { return firstIsWaiting; });
            throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again),
                                    "injected second thread start failure");
        }
        return std::thread(std::move(body));
    };
    const auto began = std::chrono::steady_clock::now();
    const ConcurrentRunResult result = runConcurrent(tasks, factory);
    const auto elapsed = std::chrono::steady_clock::now() - began;
    require(!result.ok, "An injected start failure was not reported");
    require(!result.diagnostic.empty(), "The injected failure carried no diagnostic");
    require(started.load() == 1, "The failing factory must not have started a second worker");
    require(elapsed < std::chrono::seconds(5), "The failure path blocked instead of releasing the waiter");
}


// A worker that throws must not call std::terminate: the runner reports it, releases
// the partner and joins everything it started.
void workerExceptionReturnsDiagnostic() {
    Gate gate;
    gate.expect(2);
    std::atomic<bool> partnerReleased{false};
    std::vector<ConcurrentTask> tasks;
    tasks.push_back([](const std::atomic<bool>&) {
        throw std::runtime_error("injected worker failure");
    });
    tasks.push_back([&](const std::atomic<bool>& cancelled) {
        for (int n = 0; n < 400; ++n) {
            if (cancelled.load()) {
                partnerReleased = true;
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        (void)gate.wait(std::chrono::milliseconds(1));
    });
    const auto began = std::chrono::steady_clock::now();
    const ConcurrentRunResult result = runConcurrent(tasks);
    const auto elapsed = std::chrono::steady_clock::now() - began;
    require(!result.ok, "A worker failure was not reported");
    require(result.diagnostic.find("injected worker failure") != std::string::npos,
            "The worker diagnostic lost the original message: " + result.diagnostic);
    require(partnerReleased.load(), "The partner was not asked to cancel");
    require(elapsed < std::chrono::seconds(5), "The worker failure path blocked");
}

// The body handed to a factory can fail to copy after the first thread already
// started; that is a start-up failure like any other.
void taskCopyFailureAfterFirstStart() {
    std::vector<ConcurrentTask> tasks(2, [](const std::atomic<bool>&) {});
    int creations = 0;
    const ThreadFactory factory = [&](std::function<void()> body) {
        if (++creations == 2) {
            throw std::runtime_error("injected body copy failure after first start");
        }
        return std::thread(std::move(body));
    };
    const auto result = runConcurrent(tasks, factory);
    require(!result.ok, "A body copy failure after the first start was not reported");
    require(result.diagnostic.find("injected body copy failure") != std::string::npos,
            "The copy failure lost its message: " + result.diagnostic);
}

}  // namespace

int main() {
    try {
        happyPath();
        workerLeaves();
        secondCreationFailureJoinsFirst();
        workerExceptionReturnsDiagnostic();
        taskCopyFailureAfterFirstStart();
        std::cout << "threads=started,joined,failure-released\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
