#include "engines/kodama/tree.hpp"

#include <kodama/tree.hpp>
#include <kodama/tree_builder.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <typeinfo>

#include "engines/kodama/nodes/alternate.hpp"
#include "engines/kodama/nodes/charge.hpp"
#include "engines/kodama/nodes/counter.hpp"
#include "engines/kodama/nodes/grasp.hpp"
#include "engines/kodama/nodes/is_battery_low.hpp"
#include "engines/kodama/nodes/is_positive.hpp"
#include "engines/kodama/nodes/move_to.hpp"
#include "engines/kodama/nodes/noop.hpp"
#include "engines/kodama/nodes/read_integer.hpp"
#include "engines/kodama/nodes/running.hpp"
#include "engines/kodama/nodes/wait_for_item.hpp"
#include "engines/kodama/nodes/write_integer.hpp"

namespace kodama_engine {
namespace {

const kodama::TreeBuilder& builder() {
  static const kodama::TreeBuilder builder = [] {
    kodama::TreeBuilder builder;

    builder.register_node<Noop>("Noop");
    builder.register_node<Running>("Running");
    builder.register_node<Counter>("Counter");
    builder.register_node<ReadInteger>("ReadInteger");
    builder.register_node<WriteInteger>("WriteInteger");
    builder.register_condition<Alternate>("Alternate");
    builder.register_condition<IsPositive>("IsPositive");
    builder.register_condition<IsBatteryLow>("IsBatteryLow");
    builder.register_node<MoveTo>("MoveTo");
    builder.register_node<WaitForItem>("WaitForItem");
    builder.register_node<Grasp>("Grasp");
    builder.register_node<Charge>("Charge");

    return builder;
  }();

  return builder;
}

}  // namespace

Tree::Tree(const std::string& file, const std::string& id) {
  const std::string path = std::string(BENCH_TREE_DIRECTORY) + "/kodama/" + file + ".xml";
  std::ifstream in(path, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  tree_ = builder().build({{text.str(), path}}, id, blackboard_);

  // tick 前なので、値は <Variable> の初期値。SubTree の非公開キー（名前に / を含む）は除く
  for (const auto& [key, slot] : blackboard_->slots()) {
    if (key.find('/') == std::string::npos && *slot->type->type == typeid(int64_t))
      variables_.emplace_back(key, blackboard_->get<int64_t>(key));
  }
  std::sort(variables_.begin(), variables_.end());
}

}  // namespace kodama_engine
