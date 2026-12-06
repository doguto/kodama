#pragma once
#include <cstdint>
#include <vector>

#include "kodama/detail/runtime/node.hpp"
#include "kodama/detail/runtime/strand.hpp"

namespace kodama::runtime {

// Parallel / ParallelAll。子ごとに strand を持ち、tick ごとにまだ終わっていない子を回す
class ParallelNode final : public Node {
 public:
  ParallelNode(Tree& tree, bool wait_for_all, const std::vector<uint32_t>& children, int32_t success_threshold, int32_t failure_threshold);

  NodeResult tick(Context&) override;
  void halt() override;

 private:
  bool wait_for_all_;
  std::vector<uint32_t> children_;
  std::vector<Strand> strands_;
  std::vector<Status> results_;
  int32_t success_threshold_;
  int32_t failure_threshold_;
};

}  // namespace kodama::runtime
