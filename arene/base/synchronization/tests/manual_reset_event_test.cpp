// Copyright 2026, Toyota Motor Corporation
//
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "arene/base/synchronization/manual_reset_event.hpp"

#include <pthread.h>

#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <system_error>
#include <thread>

#include <gtest/gtest.h>

namespace {

using arene::base::manual_reset_event;

/// @brief POSIX signal that interrupts a thread stuck in @c sem_wait.
constexpr int wake_signal = SIGUSR1;

/// @brief Handler for @c wake_signal. It does nothing: delivering the signal is enough to make @c sem_wait fail with
/// @c EINTR.
extern "C" void ignore_wake_signal(int /*signal*/) {}

/// @brief Installs @c ignore_wake_signal for @c wake_signal and restores the previous handler on destruction.
///
/// The test needs its own handler because the default action for @c SIGUSR1 terminates the process, so sending
/// @c wake_signal to a stuck thread would kill the test binary. The handler is process-wide state shared with every
/// other test in the binary, so it must be restored when the test ends, including when the test exits early on an
/// exception. A scope guard does both.
///
/// The handler is installed without @c SA_RESTART. POSIX never restarts @c sem_wait after a signal handler in any
/// case, so a blocked @c sem_wait always returns @c EINTR.
class wake_signal_handler {
 public:
  wake_signal_handler() {
    struct sigaction action {};
    action.sa_handler = &ignore_wake_signal;
    static_cast<void>(sigemptyset(&action.sa_mask));
    if (sigaction(wake_signal, &action, &previous_) != 0) {
      throw std::system_error(errno, std::system_category());
    }
  }
  ~wake_signal_handler() { static_cast<void>(sigaction(wake_signal, &previous_, nullptr)); }
  wake_signal_handler(wake_signal_handler const&) = delete;
  auto operator=(wake_signal_handler const&) -> wake_signal_handler& = delete;
  wake_signal_handler(wake_signal_handler&&) = delete;
  auto operator=(wake_signal_handler&&) -> wake_signal_handler& = delete;

 private:
  /// @brief The handler that was installed before this one.
  struct sigaction previous_ {};
};

/// @test Redundant calls are no-ops across repeated cycles: @c signal on a signalled event, @c reset on an
/// unsignalled event, and @c wait on a signalled event all return without blocking.
TEST(ManualResetEvent, RepeatedSignalAndResetCyclesDoNotBlock) {
  manual_reset_event event;
  event.reset();

  for (std::size_t cycle = 0U; cycle < 3U; ++cycle) {
    event.signal();
    event.signal();
    event.wait();
    event.wait();
    event.reset();
    event.reset();
  }
}

/// @test A thread blocked in @c wait is woken by @c signal, and the event can be reset and reused afterwards.
TEST(ManualResetEvent, WaitBlocksUntilSignalledAcrossCycles) {
  manual_reset_event event;

  for (std::size_t cycle = 0U; cycle < 3U; ++cycle) {
    std::atomic<bool> woken{false};
    std::thread waiter([&event, &woken] {
      event.wait();
      woken.store(true, std::memory_order_release);
    });

    // Give the waiter time to block in `wait`, so the test covers the semaphore path.
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_FALSE(woken.load(std::memory_order_acquire)) << "cycle " << cycle << ": wait() returned before signal()";

    event.signal();
    waiter.join();
    EXPECT_TRUE(woken.load(std::memory_order_acquire)) << "cycle " << cycle;

    event.reset();
  }
}

/// @test Concurrent calls to `reset` on a signalled event all complete without blocking forever.
///
/// Before the fix, `reset` read the signalled flag and stored it as two separate steps, so multiple threads could
/// all observe the event as signalled and all then wait on the single relay token left by `signal`, leaving every
/// caller but one blocked forever. The race window is only a few instructions wide, so this test releases all
/// racing threads from a tight spin-wait (rather than e.g. a `latch`, whose own OS-level wakeup jitter was large
/// enough in practice to mask the race entirely) and repeats across many iterations to make a reintroduced race
/// show up reliably instead of intermittently.
TEST(ManualResetEvent, ConcurrentResetDoesNotHang) {
  constexpr std::size_t iterations = 200U;
  constexpr std::size_t thread_count = 16U;
  constexpr std::chrono::seconds timeout{5};

  wake_signal_handler const handler{};

  for (std::size_t iter = 0U; (iter < iterations) && !HasFailure(); ++iter) {
    manual_reset_event event;
    event.signal();

    std::atomic<bool> release{false};
    std::atomic<std::size_t> ready{0U};
    // `returned`: `reset` returned normally. `exited`: the thread is done with `event` and can be joined.
    std::array<std::atomic<bool>, thread_count> returned{};
    std::array<std::atomic<bool>, thread_count> exited{};
    std::array<std::thread, thread_count> threads;

    for (std::size_t idx = 0U; idx < thread_count; ++idx) {
      threads.at(idx) = std::thread([&event, &release, &ready, &returned, &exited, idx] {
        ready.fetch_add(1U, std::memory_order_relaxed);
        while (!release.load(std::memory_order_acquire)) {
        }
        try {
          event.reset();
          returned.at(idx).store(true, std::memory_order_release);
        } catch (std::system_error const&) {
          // `wake_signal` interrupted a stuck `reset`; the check below has already reported the failure.
        }
        exited.at(idx).store(true, std::memory_order_release);
      });
    }

    while (ready.load(std::memory_order_relaxed) < thread_count) {
    }
    release.store(true, std::memory_order_release);

    auto const deadline = std::chrono::steady_clock::now() + timeout;
    std::size_t finished = 0U;
    while (true) {
      finished = 0U;
      for (auto const& flag : returned) {
        finished += flag.load(std::memory_order_acquire) ? 1U : 0U;
      }
      if ((finished == thread_count) || (std::chrono::steady_clock::now() >= deadline)) {
        break;
      }
      std::this_thread::yield();
    }

    EXPECT_EQ(finished, thread_count) << "iteration " << iter << ": " << (thread_count - finished)
                                      << " thread(s) did not return from reset()";

    // A thread stuck in `reset` is blocked in `sem_wait`, and calling `signal` again cannot wake every such thread:
    // after the first call the event stays signalled, so later calls do not post. Send `wake_signal` to each thread
    // that has neither returned from `reset` nor exited. `sem_wait` fails with EINTR, `reset` throws, and the thread
    // exits. Repeat the signal in case it lands before the thread reaches `sem_wait`. A thread that returned needs no
    // signal and is joined directly.
    for (std::size_t idx = 0U; idx < thread_count; ++idx) {
      while (!returned.at(idx).load(std::memory_order_acquire) && !exited.at(idx).load(std::memory_order_acquire)) {
        static_cast<void>(pthread_kill(threads.at(idx).native_handle(), wake_signal));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      threads.at(idx).join();
    }
  }
}

}  // namespace
