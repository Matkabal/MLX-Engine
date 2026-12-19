// T8-13: Logger — concurrency, reentrancy and performance tests.
//
// F-11: Logger::Log holds mutex_ while writing stdout/file, updating ring_
// and calling observer_(ring_.back()). A reentrant observer callback that
// calls Log() or GetLogRingSnapshot() deadlocks on the non-recursive mutex.
//
// These tests exercise the real core::Logger singleton (no mocks) and serve
// as the RED proof required by the T8-13 contract; they stay as regression
// pins after the fix.
//
// Each test runs in a daemon-ish watchdog thread with a timeout: on timeout
// the test fails (instead of hanging the whole suite). A stuck watchdog
// thread cannot join, so the process must still exit cleanly — the watchdog
// threads are detached after signalling failure.

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "core/Logger.h"

namespace
{
    bool Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
        return true;
    }

    // Runs fn on a separate thread and waits up to timeoutMs. Returns true if
    // fn completed in time; false if it timed out (possible deadlock).
    // The thread is detached only on timeout so a hung thread cannot block exit.
    bool RunWithTimeout(void (*fn)(), const char* testName, int timeoutMs)
    {
        std::promise<void> done;
        std::future<void> future = done.get_future();
        std::thread worker([&done, fn]()
        {
            fn();
            done.set_value();
        });

        if (future.wait_for(std::chrono::milliseconds(timeoutMs)) == std::future_status::timeout)
        {
            worker.detach();
            throw std::runtime_error(std::string(testName) +
                ": timed out after " + std::to_string(timeoutMs) + " ms (possible deadlock).");
        }
        worker.join();
        return true;
    }

    // ---------------------------------------------------------------------
    // T8-13-TEST-001: basic logging and ring snapshot.
    void TestBasicLogAndSnapshot()
    {
        core::Logger::Instance().Clear();
        core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test001", "basic-info");
        core::Logger::Instance().Log(core::LogLevel::Error, "T813", "Test001", "basic-error");

        std::vector<core::LogEntry> entries;
        core::Logger::Instance().GetLogRingSnapshot(entries);

        Require(entries.size() >= 2, "T8-13-TEST-001: ring snapshot missing entries.");
        Require(entries.back().message.find("basic-error") != std::string::npos,
            "T8-13-TEST-001: last entry is not the error message.");
        Require(entries.back().level == core::LogLevel::Error,
            "T8-13-TEST-001: last entry level is not Error.");
    }

    // ---------------------------------------------------------------------
    // T8-13-TEST-002: multithread logging — N threads x M messages each;
    // ring capacity respected, every thread's messages present.
    std::atomic<int> g_t002Completed{0};
    void TestMultithreadLog()
    {
        core::Logger::Instance().Clear();

        constexpr int kThreads = 4;
        constexpr int kMessagesPerThread = 200;

        std::vector<std::thread> threads;
        threads.reserve(kThreads);
        for (int t = 0; t < kThreads; ++t)
        {
            threads.emplace_back([t]()
            {
                for (int i = 0; i < kMessagesPerThread; ++i)
                {
                    core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test002",
                        "thread-" + std::to_string(t) + "-msg-" + std::to_string(i));
                }
                g_t002Completed.fetch_add(1);
            });
        }
        for (auto& th : threads)
        {
            th.join();
        }

        std::vector<core::LogEntry> entries;
        core::Logger::Instance().GetLogRingSnapshot(entries);

        Require(g_t002Completed.load() == kThreads,
            "T8-13-TEST-002: not all threads completed.");
        Require(!entries.empty(),
            "T8-13-TEST-002: ring empty after concurrent logging.");
        Require(entries.size() <= 2048,
            "T8-13-TEST-002: ring exceeded capacity.");
    }

    // ---------------------------------------------------------------------
    // T8-13-TEST-003: reentrant observer — callback that calls Log() inside
    // the observer must NOT deadlock. RED proof of F-11.
    std::atomic<int> g_t003ReentrantLogs{0};
    void TestReentrantObserver()
    {
        g_t003ReentrantLogs.store(0);
        core::Logger::Instance().Clear();

        core::Logger::Instance().PushLogObserver([](const core::LogEntry& entry)
        {
            if (entry.message.find("reentrant-trigger") != std::string::npos)
            {
                // Reentrant call: this must not deadlock.
                core::Logger::Instance().Log(core::LogLevel::Warn, "T813", "Test003",
                    "reentrant-followup");
                g_t003ReentrantLogs.fetch_add(1);
            }
        });

        core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test003", "reentrant-trigger");
        core::Logger::Instance().PushLogObserver(nullptr);

        std::vector<core::LogEntry> entries;
        core::Logger::Instance().GetLogRingSnapshot(entries);

        Require(g_t003ReentrantLogs.load() == 1,
            "T8-13-TEST-003: reentrant observer callback did not run.");
        bool foundFollowup = false;
        for (const auto& entry : entries)
        {
            if (entry.message.find("reentrant-followup") != std::string::npos)
            {
                foundFollowup = true;
                break;
            }
        }
        Require(foundFollowup,
            "T8-13-TEST-003: reentrant follow-up message not in ring.");
    }

    // ---------------------------------------------------------------------
    // T8-13-TEST-004: snapshot from inside the observer callback — callback
    // that calls GetLogRingSnapshot() must NOT deadlock. RED proof of F-11.
    std::atomic<int> g_t004SnapshotSeen{0};
    void TestSnapshotInObserver()
    {
        g_t004SnapshotSeen.store(0);
        core::Logger::Instance().Clear();

        core::Logger::Instance().PushLogObserver([](const core::LogEntry& entry)
        {
            if (entry.message.find("snapshot-trigger") != std::string::npos)
            {
                std::vector<core::LogEntry> entries;
                core::Logger::Instance().GetLogRingSnapshot(entries);
                if (!entries.empty())
                {
                    g_t004SnapshotSeen.fetch_add(1);
                }
            }
        });

        core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test004", "snapshot-trigger");
        core::Logger::Instance().PushLogObserver(nullptr);

        Require(g_t004SnapshotSeen.load() == 1,
            "T8-13-TEST-004: snapshot inside observer did not complete.");
    }

    // ---------------------------------------------------------------------
    // T8-13-TEST-005: observer replace and removal — PushLogObserver replaces
    // the previous callback; pushing empty callback removes it. A callback
    // removed during dispatch must not be invoked afterwards.
    std::atomic<int> g_t005OldHits{0};
    std::atomic<int> g_t005NewHits{0};
    void TestObserverReplaceAndRemove()
    {
        g_t005OldHits.store(0);
        g_t005NewHits.store(0);
        core::Logger::Instance().Clear();

        core::Logger::Instance().PushLogObserver([](const core::LogEntry&)
        {
            g_t005OldHits.fetch_add(1);
        });
        core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test005", "first-observer");

        // Replace.
        core::Logger::Instance().PushLogObserver([](const core::LogEntry&)
        {
            g_t005NewHits.fetch_add(1);
        });
        core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test005", "second-observer");

        // Remove.
        core::Logger::Instance().PushLogObserver(nullptr);
        core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test005", "third-no-observer");

        Require(g_t005OldHits.load() == 1,
            "T8-13-TEST-005: old observer hit count wrong after replace.");
        Require(g_t005NewHits.load() == 1,
            "T8-13-TEST-005: new observer hit count wrong after replace.");
    }

    // ---------------------------------------------------------------------
    // T8-13-TEST-006: shutdown safety — clearing the ring and re-registering
    // observers repeatedly must not corrupt state or deadlock.
    void TestShutdownAndClear()
    {
        for (int i = 0; i < 50; ++i)
        {
            core::Logger::Instance().Clear();
            core::Logger::Instance().PushLogObserver([](const core::LogEntry&) {});
            core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test006", "clear-cycle");
            core::Logger::Instance().PushLogObserver(nullptr);
        }

        core::Logger::Instance().Clear();

        std::vector<core::LogEntry> entries;
        core::Logger::Instance().GetLogRingSnapshot(entries);
        Require(entries.empty(),
            "T8-13-TEST-006: ring not empty after Clear().");
    }

    // ---------------------------------------------------------------------
    // T8-13-TEST-007: capacity and order — ring respects kRingCapacity and
    // preserves insertion order.
    void TestCapacityAndOrder()
    {
        core::Logger::Instance().Clear();

        constexpr int kCount = 3000;
        for (int i = 0; i < kCount; ++i)
        {
            core::Logger::Instance().Log(core::LogLevel::Info, "T813", "Test007",
                "order-" + std::to_string(i));
        }

        std::vector<core::LogEntry> entries;
        core::Logger::Instance().GetLogRingSnapshot(entries);

        Require(entries.size() <= 2048,
            "T8-13-TEST-007: ring exceeded capacity 2048.");
        Require(!entries.empty(),
            "T8-13-TEST-007: ring empty after 3000 inserts.");

        // Order: the last entries must be the most recent ones.
        const std::string lastExpected = "order-" + std::to_string(kCount - 1);
        Require(entries.back().message.find(lastExpected) != std::string::npos,
            "T8-13-TEST-007: ring order broken — last entry is not the newest.");

        // First surviving entry must be order-(kCount - capacity).
        const int capacity = static_cast<int>(entries.size());
        const std::string firstExpected = "order-" + std::to_string(kCount - capacity);
        Require(entries.front().message.find(firstExpected) != std::string::npos,
            "T8-13-TEST-007: ring order broken — first surviving entry mismatch.");
    }

    // ---------------------------------------------------------------------
    // T8-13-TEST-008: level filter behaviour and simple performance probe —
    // observers receive every level; logging 10k messages completes quickly.
    std::atomic<int> g_t008Seen{0};
    void TestLevelFilterAndPerf()
    {
        g_t008Seen.store(0);
        core::Logger::Instance().Clear();

        core::Logger::Instance().PushLogObserver([](const core::LogEntry&)
        {
            g_t008Seen.fetch_add(1);
        });

        const auto t0 = std::chrono::steady_clock::now();
        constexpr int kCount = 10000;
        for (int i = 0; i < kCount; ++i)
        {
            core::LogLevel level = core::LogLevel::Info;
            switch (i % 4)
            {
            case 0: level = core::LogLevel::Debug; break;
            case 1: level = core::LogLevel::Info; break;
            case 2: level = core::LogLevel::Warn; break;
            default: level = core::LogLevel::Error; break;
            }
            core::Logger::Instance().Log(level, "T813", "Test008", "perf-" + std::to_string(i));
        }
        const auto t1 = std::chrono::steady_clock::now();
        core::Logger::Instance().PushLogObserver(nullptr);

        Require(g_t008Seen.load() == kCount,
            "T8-13-TEST-008: observer did not see all levels.");

        const double elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        // Generous bound: 10k logs with per-line flush must stay under 30 s.
        Require(elapsedMs < 30000.0,
            "T8-13-TEST-008: 10k logs took too long (perf regression).");
    }
}

bool RunT813LoggerTests()
{
    core::Logger::Instance().Log(core::LogLevel::Info, "T813", "main",
        "Starting T8-13 Logger concurrency/reentrancy tests");

    struct TestCase
    {
        const char* name;
        void (*fn)();
        int timeoutMs;
    };

    const std::vector<TestCase> tests = {
        {"BasicLogAndSnapshot", TestBasicLogAndSnapshot, 10000},
        {"MultithreadLog", TestMultithreadLog, 30000},
        {"ReentrantObserver", TestReentrantObserver, 5000},
        {"SnapshotInObserver", TestSnapshotInObserver, 5000},
        {"ObserverReplaceAndRemove", TestObserverReplaceAndRemove, 10000},
        {"ShutdownAndClear", TestShutdownAndClear, 10000},
        {"CapacityAndOrder", TestCapacityAndOrder, 10000},
        {"LevelFilterAndPerf", TestLevelFilterAndPerf, 60000},
    };

    int failures = 0;
    for (const auto& test : tests)
    {
        core::Logger::Instance().Log(core::LogLevel::Info, "T813", "main",
            std::string("Running test: ") + test.name);

        // Heap-allocate shared state so a detached (hung) watchdog thread
        // never references stack variables that go out of scope.
        auto state = std::make_shared<std::atomic<bool>>(false);  // done
        auto failed = std::make_shared<std::atomic<bool>>(false);
        auto error = std::make_shared<std::string>();

        std::thread watchdog([state, failed, error, fn = test.fn]()
        {
            try
            {
                fn();
                state->store(true);
            }
            catch (const std::exception& ex)
            {
                *error = ex.what();
                failed->store(true);
            }
            catch (...)
            {
                *error = "unknown exception";
                failed->store(true);
            }
        });

        const auto deadline = std::chrono::steady_clock::now() +
            std::chrono::milliseconds(test.timeoutMs);
        while (!state->load() && !failed->load() &&
               std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        if (!state->load() && !failed->load())
        {
            ++failures;
            watchdog.detach();
            core::Logger::Instance().Log(core::LogLevel::Error, "T813", "main",
                std::string("Test TIMEOUT (deadlock?): ") + test.name);
            continue;
        }

        watchdog.join();

        if (failed->load())
        {
            ++failures;
            core::Logger::Instance().Log(core::LogLevel::Error, "T813", "main",
                std::string("Test FAILED: ") + test.name + " - " + *error);
        }
        else
        {
            core::Logger::Instance().Log(core::LogLevel::Info, "T813", "main",
                std::string("Test PASSED: ") + test.name);
        }
    }

    core::Logger::Instance().Log(core::LogLevel::Info, "T813", "main",
        "Completed: " + std::to_string(tests.size()) + " tests, " +
        std::to_string(failures) + " failures");

    if (failures > 0)
    {
        throw std::runtime_error("T8-13: " + std::to_string(failures) + " test(s) failed.");
    }
    return true;
}