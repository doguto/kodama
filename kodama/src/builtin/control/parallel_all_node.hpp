#pragma once
#include <cstdint>
#include <vector>

#include "kodama/detail/runtime/node.hpp"
#include "kodama/detail/runtime/strand.hpp"

namespace kodama::builtin {

class ParallelAllNode final : public Node {
 public:
  ParallelAllNode(Tree& tree, const std::vector<uint32_t>& children, int32_t failure_threshold);

  NodeResult tick(Context&) override;
  void halt() override;

 private:
  std::vector<uint32_t> children_;
  std::vector<Strand> strands_;
  std::vector<Status> results_;
  int32_t failure_threshold_;
};

}  // namespace kodama::builtin
