#pragma once
#include <cassert>

#include "kodama/core/status.hpp"
#include "kodama/component/context.hpp"
#include "kodama/runtime/node.hpp"

namespace kodama {

// すぐ終わる葉。Running を返さず、1 tick の中で続けて実行される
class SyncAction : public Node {
 protected:
  SyncAction() = default;

  static constexpr NodeResult done(const Status status) {
    assert(status != Status::Running && "SyncAction cannot return Running");
    return Node::done(status);
  }

 private:
  using Node::enable_check;
  using Node::stay;
};

}  // namespace kodama
