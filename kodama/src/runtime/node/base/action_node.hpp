#pragma once
#include <memory>

#include "kodama/detail/runtime/node.hpp"
#include "kodama/node/action.hpp"

namespace kodama::runtime {

class ActionNode final : public Node {
 public:
  explicit ActionNode(std::unique_ptr<Action> action);

  NodeResult tick(Context& context) override;
  void halt() override;

 private:
  std::unique_ptr<Action> action_;
  bool running_ = false;
};

}  // namespace kodama::runtime
