#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/context.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/node/registry.hpp"
#include "kodama/runtime/executor.hpp"
#include "kodama/runtime/inbox.hpp"
#include "kodama/runtime/invalidation.hpp"
#include "kodama/runtime/waker.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/tree/definition.hpp"

namespace kodama {

// One running instance of a TreeDef: instantiates the leaves (resolving their
// ports against the blackboard) and ties the runtime parts together.
// The tick thread calls tick(); other threads use post() / wake().
class Tree {
 public:
  Tree(std::shared_ptr<const TreeDef> def, const Registry& registry,
       std::shared_ptr<Blackboard> bb = std::make_shared<Blackboard>());
  Tree(const Tree&) = delete;
  Tree& operator=(const Tree&) = delete;

  // --- tick thread
  Status tick() {
    inbox_.drain(*bb_);
    ctx_.new_tick();
    return exec_->tick();
  }
  void halt() { exec_->halt(); }
  bool sleep(std::chrono::microseconds d) { return waker_.sleep(d); }  // true if woken

  // --- any thread
  void wake() { waker_.wake(); }
  void post(Inbox::Fn f) { inbox_.post(std::move(f)); }  // applied at the start of the next tick

  // --- inspection
  Blackboard& blackboard() { return *bb_; }
  const TreeDef& definition() const { return *def_; }
  size_t size() const { return def_->size(); }
  const std::vector<std::string>& names() const { return def_->names; }
  Status status(uint32_t i) const { return exec_->state().status[i]; }
  const std::vector<uint32_t>& running_path() const { return exec_->running_path(); }
  void set_tracer(Tracer* t) { exec_->set_tracer(t); }

 private:
  // declaration order = construction order
  std::shared_ptr<const TreeDef> def_;
  std::shared_ptr<Blackboard> bb_;
  std::vector<std::unique_ptr<Leaf>> leaves_;
  Invalidation inv_;
  Ctx ctx_;
  std::unique_ptr<Executor> exec_;
  Inbox inbox_;
  Waker waker_;
};

}  // namespace kodama
