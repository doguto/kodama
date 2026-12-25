#include "builder/generator/generator.hpp"

#include <utility>

#include "builder/generator/node_generator.hpp"
#include "builder/generator/tree_size.hpp"

namespace kodama::builder {

namespace {

// すべてのキーのスロットを作る。型は Analyzer で確定・検査済み
void create_slots(const ir::Tree& tree, Blackboard& blackboard) {
  if (!tree.slot_layout.empty()) blackboard.allocate(tree.slot_layout);
  for (auto& [key, type] : tree.keys) blackboard.slot(key, *type);
}

// 既に値のあるスロットはそのままにする
void write_initial_values(const ir::Tree& tree, Blackboard& blackboard) {
  for (auto& variable : tree.variables) {
    if (!variable.initial_value) continue;

    SlotBase* slot = blackboard.find(variable.name);
    if (slot->version != 0) continue;

    if (!slot->type->parse(*slot, *variable.initial_value)) {
      throw Error(
          to_string(variable.location) + ": <Variable " + variable.name + ">: bad initial value '" + *variable.initial_value + "'");
    }
  }
}

}  // namespace

std::unique_ptr<Tree> Generator::generate(const ir::Tree& tree, std::shared_ptr<Blackboard> blackboard) const {
  create_slots(tree, *blackboard);
  write_initial_values(tree, *blackboard);

  const TreeSize size = measure(*tree.root);
  std::unique_ptr<Tree> out(new Tree(size.node_count, size.max_depth, blackboard));
  out->nodes_ = NodeGenerator(registry_, tree.environment, *out, *blackboard, out->context_, out->node_memory_).generate(*tree.root);
  out->initialize();
  return out;
}

}  // namespace kodama::builder
