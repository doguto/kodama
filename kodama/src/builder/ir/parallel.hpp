#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/multiple_children_node.hpp"

namespace kodama::builder::ir {

// しきい値は Analyzer が確定したもので、どちらも 1 から子の数まで
class Parallel final : public MultipleChildrenNode {
 public:
  Parallel(
    std::string name,
    const Location& location,
    int32_t success_threshold,
    int32_t failure_threshold,
    std::vector<std::unique_ptr<Node>> children
  )
      : MultipleChildrenNode(std::move(name), location, std::move(children)),
        success_threshold(success_threshold),
        failure_threshold(failure_threshold) {}

  void accept(Visitor& visitor) const override;

  int32_t success_threshold;
  int32_t failure_threshold;
};

}  // namespace kodama::builder::ir
