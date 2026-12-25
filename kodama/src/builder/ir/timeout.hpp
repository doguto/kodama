#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "builder/ir/single_child_node.hpp"

namespace kodama::builder::ir {

class Timeout final : public SingleChildNode {
 public:
  Timeout(std::string name, const Location& location, int32_t milliseconds, std::unique_ptr<Node> child)
      : SingleChildNode(std::move(name), location, std::move(child)), milliseconds(milliseconds) {}

  void accept(Visitor& visitor) const override;

  int32_t milliseconds;
};

}  // namespace kodama::builder::ir
