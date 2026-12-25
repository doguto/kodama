#pragma once
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <utility>
#include <vector>

#include "builder/generator/component_instantiator.hpp"
#include "builder/ir/visitor.hpp"
#include "kodama/blackboard/blackboard.hpp"
#include "kodama/component/context.hpp"
#include "kodama/runtime/node.hpp"
#include "kodama/tree.hpp"
#include "script/check/environment.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::builder {

// IR の木を前順にたどり、実行時のノードを memory に並べて作る
class NodeGenerator final : private ir::Visitor {
 public:
  // tree はノードを実行する Tree
  NodeGenerator(
    const ComponentRegistry& registry,
    const script::Environment& environment,
    Tree& tree,
    Blackboard& blackboard,
    Context& context,
    std::pmr::memory_resource& memory
  );

  // 根の index は 0
  std::vector<NodePointer> generate(const ir::Node& root);

 private:
  void visit(const ir::Action& node) override;
  void visit(const ir::Script& node) override;
  void visit(const ir::Constant& node) override;
  void visit(const ir::Decorator& node) override;
  void visit(const ir::Repeat& node) override;
  void visit(const ir::Retry& node) override;
  void visit(const ir::Timeout& node) override;
  void visit(const ir::Delay& node) override;
  void visit(const ir::If& node) override;
  void visit(const ir::While& node) override;
  void visit(const ir::CustomDecorator& node) override;
  void visit(const ir::Control& node) override;
  void visit(const ir::Parallel& node) override;
  void visit(const ir::ParallelAll& node) override;
  void visit(const ir::IfElse& node) override;
  void visit(const ir::Switch& node) override;
  void visit(const ir::CustomControl& node) override;

  template <typename T, typename... Arguments>
  T& place(Arguments&&... arguments);

  // まとめたノードは Control ではなく、子を添字ではなく直接持つ
  template <typename T>
  void place_sync(const ir::Control& node);

  // 登録された種別を作る。Base は Node・Decorator・Control
  template <typename Base>
  void place_component(const ir::Node& node, const std::string& type, const ir::Ports& ports);

  // ノードを次の index に加える
  void add(NodePointer node);

  // 直前に加えたノードの子を作る
  void generate_child(const ir::SingleChildNode& node);
  void generate_children(const ir::MultipleChildrenNode& node);

  std::unique_ptr<script::BooleanEvaluator> compile(const script::Expression& condition) const;

  const script::Environment& environment_;
  Tree& tree_;
  Blackboard& blackboard_;
  Context& context_;
  std::pmr::memory_resource& memory_;
  ComponentInstantiator instantiator_;

  std::vector<NodePointer> nodes_;
};

}  // namespace kodama::builder
