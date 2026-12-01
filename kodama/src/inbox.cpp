#include "kodama/runtime/inbox.hpp"

namespace kodama {

void Inbox::post(Fn f) {
  std::lock_guard lk(mu_);
  q_.push_back(std::move(f));
  nonempty_.store(true, std::memory_order_release);
}

void Inbox::drain_slow(Blackboard& bb) {
  std::vector<Fn> q;
  {
    std::lock_guard lk(mu_);
    q.swap(q_);
    nonempty_.store(false, std::memory_order_relaxed);
  }
  for (auto& f : q) f(bb);
}

}  // namespace kodama
