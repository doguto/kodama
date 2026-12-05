#pragma once
#include <string>

#include "script/ast.hpp"

namespace kodama::analyzer {

// expression を text のリテラルにする。type が Unknown なら書き方から型を決める
void make_literal(script::Expression& expression, const std::string& text, script::Type type);

}  // namespace kodama::analyzer
