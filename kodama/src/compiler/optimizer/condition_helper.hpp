#pragma once
#include <memory>
#include <optional>

#include "compiler/ir.hpp"
#include "kodama/core/status.hpp"

// 定数は「条件がリテラルの <Condition>」の1つの形で表す。AlwaysSuccess / AlwaysFailure もこの形にする
namespace kodama::optimizer {

// <Condition>。副作用がなく、Running を返さない
const ir::Script* as_condition(const ir::Node& node);

// 条件がリテラルの <Condition> なら、いつも返す Status
std::optional<Status> constant_status(const ir::Node& node);

// origin の名前と位置で、condition を評価する <Condition> を作る。リテラルだけの部分は畳む
std::unique_ptr<ir::Node> make_condition(script::Expression condition, const ir::Node& origin);

// origin の名前と位置で、いつも status を返す <Condition> を作る
std::unique_ptr<ir::Node> make_constant(Status status, const ir::Node& origin);

// ほかのノードと共有していれば複製してから、リテラルだけの部分を畳む
void fold_constants(std::shared_ptr<script::Code>& code);

}  // namespace kodama::optimizer
