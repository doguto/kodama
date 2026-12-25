#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/node.hpp"

namespace kodama::builder::ir {

// 子を1つ以上持つノードの共通部分
class MultipleChildrenNode : public Node {
 public:
  std::vector<std::unique_ptr<Node>> children;

 protected:
  MultipleChildrenNode(std::string name, const Location& location, std::vector<std::unique_ptr<Node>> children)
      : Node(std::move(name), location), children(std::move(children)) {}
};

}  // namespace kodama::builder::ir
