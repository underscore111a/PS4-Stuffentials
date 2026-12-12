// PS4 Stuffentials - minimal mutex abstraction.
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The PS4 build has no working pthread implementation, so std::mutex cannot be
// used there. Every lock in this app guards state that is only touched from the
// main thread, so on PS4 the mutex degrades to a no-op. On the host build the
// real std::mutex is used.
#pragma once

#ifdef STF_PS4

namespace stf {

struct Mutex {
  void lock() {}
  void unlock() {}
};

template <typename M>
struct LockGuard {
  explicit LockGuard(M&) {}
};

}  // namespace stf

#else

#include <mutex>

namespace stf {

using Mutex = std::mutex;

template <typename M>
using LockGuard = std::lock_guard<M>;

}  // namespace stf

#endif
