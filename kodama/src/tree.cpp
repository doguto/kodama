#include "kodama/tree.hpp"

#include <utility>

namespace kodama {

Tree::Tree(std::shared_ptr<const TreeDefinition> definition, std::vector<std::unique_ptr<Leaf>> leaves, std::shared_ptr<Blackboard> blackboard)
    : definition_(std::move(definition)), blackboard_(std::move(blackboard)), leaves_(std::move(leaves)) {
  invalidation_.initialize(*definition_, leaves_);
  executor_ = std::make_unique<Executor>(*definition_, leaves_, invalidation_, context_);
}

}  // namespace kodama
