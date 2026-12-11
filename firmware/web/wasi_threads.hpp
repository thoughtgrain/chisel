// The browser build runs on one thread: the page calls the audio render, the UI and
// the screen in turn. These stand in for what libc++ leaves out without threads.
// Only the browser build includes this (make web), with -include.
#pragma once
#include <chrono>
#include <mutex>
namespace std { inline namespace __1 {
struct mutex { void lock() {} void unlock() {} bool try_lock() { return true; } };
struct thread {
  thread() = default;
  template <class F, class... A> explicit thread(F&&, A&&...) {}  // card streaming has no thread to run on here
  bool joinable() const { return false; }
  void join() {}
};
namespace this_thread { template <class R, class P> void sleep_for(const chrono::duration<R, P>&) {} }
} }
