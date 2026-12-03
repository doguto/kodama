#include "engines/kodama/tree.hpp"

#include <kodama/tree.hpp>
#include <kodama/tree/tree_file.hpp>

#include <cstdint>
#include <memory>
#include <string>

#include "engines/kodama/nodes.hpp"

namespace kodama_engine {

Tree::Tree(const std::string& file, const std::string& id) {
  kodama::TreeFile tree_file = kodama::TreeFile::load(std::string(BENCH_TREE_DIRECTORY) + "/kodama/" + file + ".xml");
  tree_ = std::make_unique<kodama::Tree>(tree_file.get(id), registry(), blackboard_);
}

Variables Tree::variables() const {
  Variables variables;
  for (const auto& declaration : tree_->definition().variables)
    variables.emplace_back(declaration.name, blackboard_->get<int64_t>(declaration.name));
  return variables;
}

}  // namespace kodama_engine
