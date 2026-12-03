#include "engines/btcpp/tree.hpp"

#include <string>

#include "engines/btcpp/nodes.hpp"

namespace btcpp_engine {

Tree::Tree(const std::string& file, const std::string& id, const Variables& variables) {
  register_nodes(factory_);
  factory_.registerBehaviorTreeFromFile(std::string(BENCH_TREE_DIRECTORY) + "/btcpp/" + file + ".xml");
  for (const auto& [key, value] : variables) set(key, value);
  tree_ = factory_.createTree(id, blackboard_);
}

}  // namespace btcpp_engine
