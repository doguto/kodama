#pragma once
#include <memory>

#include "builder/ir.hpp"
#include "kodama/core/status.hpp"

namespace kodama::builder {

// origin の名前と位置で、condition を評価する <Condition> を作る。リテラルだけの部分は畳み、リテラルになれば定数にする
std::unique_ptr<ir::Node> replace_with_condition_node(script::Expression condition, const ir::Node& origin);

// origin の名前と位置で、いつも status を返す定数を作る
std::unique_ptr<ir::Node> replace_with_constant_node(Status status, const ir::Node& origin);

}  // namespace kodama::builder
