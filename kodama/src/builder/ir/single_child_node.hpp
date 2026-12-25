#pragma once
#include <memory>
#include <string>
#include <utility>

#include "builder/ir/node.hpp"

namespace kodama::builder::ir {

// 子をちょうど1つ持つノードの共通部分
class SingleChildNode : public Node {
 public:
  std::unique_ptr<Node> child;

 protected:
  SingleChildNode(std::string name, const Location& location, std::unique_ptr<Node> child)
      : Node(std::move(name), location), child(std::move(child)) {}
};

}  // namespace kodama::builder::ir
