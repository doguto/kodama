#pragma once
#include <string>

#include "kodama/core/location.hpp"
#include "script/ast/expression.hpp"
#include "script/check/type.hpp"

namespace kodama::script {

// text を type のリテラルとして読む。type が Unknown なら書き方から型を決める
ExpressionPointer read_literal(const Location& location, const std::string& text, Type type);

}  // namespace kodama::script
