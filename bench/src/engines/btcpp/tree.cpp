#include "engines/btcpp/tree.hpp"

#include <string>

#include "engines/btcpp/nodes/charge.hpp"
#include "engines/btcpp/nodes/contest.hpp"
#include "engines/btcpp/nodes/counter.hpp"
#include "engines/btcpp/nodes/grasp.hpp"
#include "engines/btcpp/nodes/is_battery_low.hpp"
#include "engines/btcpp/nodes/is_positive.hpp"
#include "engines/btcpp/nodes/move_to.hpp"
#include "engines/btcpp/nodes/noop.hpp"
#include "engines/btcpp/nodes/observe.hpp"
#include "engines/btcpp/nodes/running.hpp"
#include "engines/btcpp/nodes/wait_for_item.hpp"

namespace btcpp_engine {

Tree::Tree(const std::string& file, const std::string& id, const Variables& variables) {
  factory_.registerNodeType<Noop>("Noop");
  factory_.registerNodeType<Running>("Running");
  factory_.registerNodeType<Observe>("Observe");
  factory_.registerNodeType<Counter>("Counter");
  factory_.registerNodeType<IsPositive>("IsPositive");
  factory_.registerNodeType<IsBatteryLow>("IsBatteryLow");
  factory_.registerNodeType<MoveTo>("MoveTo");
  factory_.registerNodeType<WaitForItem>("WaitForItem");
  factory_.registerNodeType<Grasp>("Grasp");
  factory_.registerNodeType<Charge>("Charge");
  contest::register_nodes(factory_);

  factory_.registerBehaviorTreeFromFile(std::string(BENCH_TREE_DIRECTORY) + "/btcpp/" + file + ".xml");

  for (const auto& [key, value] : variables) set(key, value);

  tree_ = factory_.createTree(id, blackboard_);
}

}  // namespace btcpp_engine
