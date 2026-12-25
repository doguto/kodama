#include "builder/optimizer/single_child_optimizer.hpp"

#include "builder/ir/control.hpp"
#include "builder/ir/parallel.hpp"
#include "builder/ir/parallel_all.hpp"
#include "core/as.hpp"

namespace kodama::builder {

bool SingleChildOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  ir::MultipleChildrenNode* parent = nullptr;
  if (auto* control = as<ir::Control>(*node)) parent = control;
  if (auto* parallel = as<ir::Parallel>(*node)) parent = parallel;
  if (auto* parallel_all = as<ir::ParallelAll>(*node)) parent = parallel_all;

  if (!parent || parent->children.size() != 1) return false;

  node = std::move(parent->children.front());
  return true;
}

}  // namespace kodama::builder
