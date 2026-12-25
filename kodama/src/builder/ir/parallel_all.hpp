#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/multiple_children_node.hpp"

namespace kodama::builder::ir {

// 全部の子の終了を待つ。しきい値は Analyzer が確定したもので、1 から子の数まで
class ParallelAll final : public MultipleChildrenNode {
 public:
  ParallelAll(std::string name, const Location& location, int32_t failure_threshold, std::vector<std::unique_ptr<Node>> children)
      : MultipleChildrenNode(std::move(name), location, std::move(children)), failure_threshold(failure_threshold) {}

  void accept(Visitor& visitor) const override;

  int32_t failure_threshold;
};

}  // namespace kodama::builder::ir
