#include "engines/kodama/tree.hpp"

#include <kodama/tree.hpp>
#include <kodama/tree/tree_file.hpp>

#include <cstdint>
#include <memory>
#include <string>

#include "engines/kodama/nodes/alternate.hpp"
#include "engines/kodama/nodes/counter.hpp"
#include "engines/kodama/nodes/is_positive.hpp"
#include "engines/kodama/nodes/noop.hpp"
#include "engines/kodama/nodes/read_integer.hpp"
#include "engines/kodama/nodes/running.hpp"
#include "engines/kodama/nodes/write_integer.hpp"

namespace kodama_engine {
namespace {

const kodama::Registry& registry() {
  static const kodama::Registry registry = [] {
    kodama::Registry registry;

    registry.add<Noop>("Noop");
    registry.add<Running>("Running");
    registry.add<Counter>("Counter");
    registry.add<ReadInteger>("ReadInteger");
    registry.add<WriteInteger>("WriteInteger");
    registry.add<Alternate>("Alternate");
    registry.add("IsPositive", [](Binder& binder) { return std::make_unique<IsPositive>(binder, true); });
    registry.add("IsPositiveImpure", [](Binder& binder) { return std::make_unique<IsPositive>(binder, false); });

    return registry;
  }();

  return registry;
}

}  // namespace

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
