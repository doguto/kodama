#pragma once
#include <string>
#include <utility>

#include "builder/ir/node.hpp"
#include "builder/ir/port.hpp"

namespace kodama::builder::ir {

// 登録された Action・SyncAction
class Action final : public Node {
 public:
  Action(std::string name, const Location& location, std::string type, Ports ports)
      : Node(std::move(name), location), type(std::move(type)), ports(std::move(ports)) {}

  void accept(Visitor& visitor) const override;

  // 登録した名前
  std::string type;
  Ports ports;
};

}  // namespace kodama::builder::ir
