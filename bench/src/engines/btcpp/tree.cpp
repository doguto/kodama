#include "engines/btcpp/tree.hpp"

#include <string>

#include "engines/btcpp/nodes/alternate.hpp"
#include "engines/btcpp/nodes/counter.hpp"
#include "engines/btcpp/nodes/is_positive.hpp"
#include "engines/btcpp/nodes/noop.hpp"
#include "engines/btcpp/nodes/read_integer.hpp"
#include "engines/btcpp/nodes/running.hpp"
#include "engines/btcpp/nodes/write_integer.hpp"

namespace btcpp_engine {

Tree::Tree(const std::string& file, const std::string& id, const Variables& variables) {
  factory_.registerNodeType<Noop>("Noop");
  factory_.registerNodeType<Running>("Running");
  factory_.registerNodeType<Counter>("Counter");
  factory_.registerNodeType<IsPositive>("IsPositive");
  // BT.CPP には純粋性の区別がないので、同じノードを別名で登録する
  factory_.registerNodeType<IsPositive>("IsPositiveImpure");
  factory_.registerNodeType<ReadInteger>("ReadInteger");
  factory_.registerNodeType<WriteInteger>("WriteInteger");
  factory_.registerNodeType<Alternate>("Alternate");

  factory_.registerBehaviorTreeFromFile(std::string(BENCH_TREE_DIRECTORY) + "/btcpp/" + file + ".xml");

  for (const auto& [key, value] : variables) set(key, value);

  tree_ = factory_.createTree(id, blackboard_);
}

}  // namespace btcpp_engine
