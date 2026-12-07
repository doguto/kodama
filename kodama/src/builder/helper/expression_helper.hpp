#pragma once
#include "script/ast.hpp"

namespace kodama::builder {

// 値の決まったリテラルか。型の決まっていない（flexible な）リテラルは含めない
bool is_literal(const script::Expression& expression);

// リテラルの bool なら、その値を指す
const bool* literal_boolean(const script::Expression& expression);

}  // namespace kodama::builder
