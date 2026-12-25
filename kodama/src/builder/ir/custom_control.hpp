#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/multiple_children_node.hpp"
#include "builder/ir/port.hpp"

namespace kodama::builder::ir {

// 登録された Control
class CustomControl final : public MultipleChildrenNode {
 public:
  CustomControl(std::string name, const Location& location, std::string type, Ports ports, std::vector<std::unique_ptr<Node>> children)
      : MultipleChildrenNode(std::move(name), location, std::move(children)),
        type(std::move(type)),
        ports(std::move(ports)) {}

  void accept(Visitor& visitor) const override;

  // 登録した名前
  std::string type;
  Ports ports;
};

}  // namespace kodama::builder::ir
