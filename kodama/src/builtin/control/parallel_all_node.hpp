#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "kodama/runtime/control.hpp"
#include "kodama/detail/runtime/strand.hpp"

namespace kodama::builtin {

class ParallelAllNode final : public Control {
 public:
  ParallelAllNode(Tree& tree, size_t number_of_children, int32_t failure_threshold);

  NodeResult tick() override;
  void halt() override;

 private:
  std::vector<Strand> strands_;
  std::vector<Status> results_;
  int32_t failure_threshold_;
};

}  // namespace kodama::builtin
