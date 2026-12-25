#pragma once
#include <memory>
#include <string>
#include <utility>

#include "builder/ir/port.hpp"
#include "builder/ir/single_child_node.hpp"

namespace kodama::builder::ir {

// 登録された Decorator
class CustomDecorator final : public SingleChildNode {
 public:
  CustomDecorator(std::string name, const Location& location, std::string type, Ports ports, std::unique_ptr<Node> child)
      : SingleChildNode(std::move(name), location, std::move(child)), type(std::move(type)), ports(std::move(ports)) {}

  void accept(Visitor& visitor) const override;

  // 登録した名前
  std::string type;
  Ports ports;
};

}  // namespace kodama::builder::ir
