#pragma once
#include <cstdint>
#include <vector>

#include "kodama/detail/runtime/node.hpp"
#include "kodama/detail/tree/kind.hpp"

namespace kodama::runtime {

// Sequence / SequenceWithMemory / Fallback
class SequenceNode final : public Node {
 public:
  SequenceNode(Kind kind, std::vector<uint32_t> children)
      : children_(std::move(children)), continue_(continue_status_of(kind)), stop_(stop_of(kind)), memory_(kind == Kind::SequenceWithMemory) {}

  // SequenceWithMemory は失敗した子から入り直す
  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;
  void halt() override;

 private:
  std::vector<uint32_t> children_;
  size_t position_ = 0;
  Status continue_;
  Status stop_;
  bool memory_;
};

}  // namespace kodama::runtime
