#pragma once
#include <memory>
#include <optional>

#include "builder/ir.hpp"
#include "kodama/core/status.hpp"

// 定数は ir::Constant の1つの形で表す。条件がリテラルの <Condition> も AlwaysSuccess / AlwaysFailure もこの形にする
namespace kodama::builder {

// <Condition>。副作用がなく、Running を返さない
const ir::Script* as_condition(const ir::Node& node);

// ir::Constant なら、いつも返す Status
std::optional<Status> constant_status(const ir::Node& node);

// origin の名前と位置で、condition を評価する <Condition> を作る。リテラルだけの部分は畳み、リテラルになれば定数にする
std::unique_ptr<ir::Node> make_condition(script::Expression condition, const ir::Node& origin);

// origin の名前と位置で、いつも status を返す定数を作る
std::unique_ptr<ir::Node> make_constant(Status status, const ir::Node& origin);

// ほかのノードと共有していれば複製してから、リテラルだけの部分を畳む
void fold_constants(std::shared_ptr<script::Code>& code);

}  // namespace kodama::builder
