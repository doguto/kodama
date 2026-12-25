#pragma once
#include <memory>
#include <memory_resource>
#include <string>
#include <vector>

#include "builder/component_registry.hpp"
#include "builder/ir/port.hpp"
#include "kodama/blackboard/blackboard.hpp"
#include "kodama/component/component.hpp"
#include "kodama/component/context.hpp"
#include "script/ast/call.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::builder {

// 登録された種別の実体を memory に作り、ポートをスロットへ結びつける
class ComponentInstantiator {
 public:
  ComponentInstantiator(
    const ComponentRegistry& registry, Blackboard& blackboard, Context& context, std::pmr::memory_resource& memory
  )
      : registry_(registry), blackboard_(blackboard), context_(context), memory_(memory) {}

  // error_prefix はエラーメッセージの先頭に付ける
  std::unique_ptr<Component, ComponentDestroyer> instantiate(
    const std::string& type, const ir::Ports& ports, const std::string& error_prefix
  ) const;

  // 式の中の Condition の呼び出し
  std::unique_ptr<script::BooleanEvaluator> instantiate_condition(const script::Call& call) const;

 private:
  // 引数の無いポートはデフォルト値にする
  void bind_ports(const std::vector<PortDeclaration>& declarations, const ir::Ports& ports, const std::string& error_prefix) const;

  const ComponentRegistry& registry_;
  Blackboard& blackboard_;
  Context& context_;
  std::pmr::memory_resource& memory_;
};

}  // namespace kodama::builder
