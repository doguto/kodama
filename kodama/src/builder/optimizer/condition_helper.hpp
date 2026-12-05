#pragma once
#include <optional>

#include "builder/ir.hpp"
#include "kodama/core/status.hpp"

// 定数は ir::Constant の1つの形で表す。条件がリテラルの <Condition> も AlwaysSuccess / AlwaysFailure もこの形にする
namespace kodama::builder {

// <Condition>。副作用がなく、Running を返さない
const ir::Script* as_condition(const ir::Node& node);

// ir::Constant なら、いつも返す Status
std::optional<Status> constant_status(const ir::Node& node);

}  // namespace kodama::builder
