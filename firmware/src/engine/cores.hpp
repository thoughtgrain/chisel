// The four tracks shared between three cores. The audio thread is one of the three: it wakes two helpers, takes tracks
// itself, and waits for the last one to finish, every 2.9 ms.
//
// Tracks are handed out in order, and a track that listens to an earlier one waits for it (Ctx::heard). An earlier track
// has always been started already, so nobody can wait in a circle. If a helper is late, the audio thread does its work.
#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <thread>

#include "dsp/common.hpp"

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

namespace magpie::engine {

inline void breathe() {  // waiting, for less time than it takes to go to sleep
#if defined(__aarch64__)
  __asm__ volatile("yield");
#elif defined(__x86_64__)
  __asm__ volatile("pause");
#endif
}

#if defined(__linux__)
// Core 0 is the screen's and Linux's. On a machine with fewer cores it fails, and nothing changes. (Asking how many there
// are doesn't work: on the unit that counts the ones this thread may use, and the audio thread may already not use 0.)
inline void stay_on(int first, int last) {
  cpu_set_t set;
  CPU_ZERO(&set);
  for (int c = first; c <= last; ++c) CPU_SET(c, &set);
  pthread_setaffinity_np(pthread_self(), sizeof set, &set);
}

class Cores {
 public:
  static constexpr int kJobs = 4, kHelpers = 2;
  using Work = void (*)(void*, int);

  Cores() {
    for (int h = 0; h < kHelpers; ++h) helpers_[static_cast<size_t>(h)] = std::thread([this, h] { help(h); });
  }
  ~Cores() {
    quit_.store(true);
    round_.fetch_add(1, std::memory_order_release);
    round_.notify_all();
    for (auto& h : helpers_) h.join();
  }
  Cores(const Cores&) = delete;
  Cores& operator=(const Cores&) = delete;

  // On the audio thread. All four are done when this comes back.
  void run(Work work, void* with) {
    work_ = work; with_ = with;
    for (auto& d : done_) d.store(false, std::memory_order_relaxed);
    left_.store(kJobs, std::memory_order_relaxed);
    next_.store(0, std::memory_order_release);  // from here on a helper may take one
    round_.fetch_add(1, std::memory_order_release);
    round_.notify_all();
    take();
    while (left_.load(std::memory_order_acquire) > 0) breathe();
  }
  void wait_for(int job) const { while (!done_[static_cast<size_t>(job)].load(std::memory_order_acquire)) breathe(); }

 private:
  void take() {
    for (;;) {
      const int k = next_.fetch_add(1, std::memory_order_acq_rel);
      if (k >= kJobs) return;
      work_(with_, k);
      done_[static_cast<size_t>(k)].store(true, std::memory_order_release);
      left_.fetch_sub(1, std::memory_order_acq_rel);
    }
  }
  void help(int h) {
    sched_param sp{};
    sp.sched_priority = 70;  // the audio thread's own
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    stay_on(2 + h, 2 + h);
    dsp::enable_flush_to_zero();
    int seen = 0;
    while (!quit_.load()) {
      round_.wait(seen, std::memory_order_acquire);
      seen = round_.load(std::memory_order_acquire);
      if (!quit_.load()) take();
    }
  }

  Work work_ = nullptr;
  void* with_ = nullptr;
  std::array<std::atomic<bool>, kJobs> done_{};
  std::atomic<int> next_{kJobs}, left_{0}, round_{0};
  std::atomic<bool> quit_{false};
  std::array<std::thread, kHelpers> helpers_;
};
#else  // in the browser there's one thread, so one core
class Cores {
 public:
  using Work = void (*)(void*, int);
  void run(Work work, void* with) { for (int k = 0; k < 4; ++k) work(with, k); }
  void wait_for(int) const {}
};
#endif

}  // namespace magpie::engine
