#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "builder/ir/single_child_node.hpp"

namespace kodama::builder::ir {

class Repeat final : public SingleChildNode {
 public:
  Repeat(std::string name, const Location& location, int32_t limit, std::unique_ptr<Node> child)
      : SingleChildNode(std::move(name), location, std::move(child)), limit(limit) {}

  void accept(Visitor& visitor) const override;

  // -1 で無限
  int32_t limit;
};

}  // namespace kodama::builder::ir
