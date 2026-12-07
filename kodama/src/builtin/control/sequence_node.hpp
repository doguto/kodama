#pragma once
#include <cstdint>
#include <vector>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

// Sequence / SequenceWithMemory
class SequenceNode final : public Node {
 public:
  // SequenceWithMemory は失敗した子から入り直す
  SequenceNode(std::vector<uint32_t> children, bool memory);

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;
  void halt() override;

 private:
  std::vector<uint32_t> children_;
  size_t position_ = 0;
  bool memory_;
};

}  // namespace kodama::builtin
