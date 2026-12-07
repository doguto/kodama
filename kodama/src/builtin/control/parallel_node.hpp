#pragma once
#include <cstdint>
#include <vector>

#include "kodama/detail/runtime/node.hpp"
#include "kodama/detail/runtime/strand.hpp"

namespace kodama::builtin {

// 子ごとに strand を持ち、成功か失敗がしきい値に届いた時点で残りの子を止める
class ParallelNode final : public Node {
 public:
  ParallelNode(Tree& tree, const std::vector<uint32_t>& children, int32_t success_threshold, int32_t failure_threshold);

  NodeResult tick(Context&) override;
  void halt() override;

 private:
  std::vector<uint32_t> children_;
  std::vector<Strand> strands_;
  std::vector<Status> results_;
  int32_t success_threshold_;
  int32_t failure_threshold_;
};

}  // namespace kodama::builtin
