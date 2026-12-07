#pragma once
#include <cstdint>
#include <vector>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::runtime {

// Sequence / SequenceWithMemory / Fallback
class SequenceNode final : public Node {
 public:
  // continue_status が続ける結果（Sequence 系は Success、Fallback は Failure）。逆の結果で止まる
  SequenceNode(std::vector<uint32_t> children, Status continue_status, bool memory);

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
