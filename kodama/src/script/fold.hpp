#pragma once
#include "script/ast.hpp"

namespace kodama::script {

// リテラルだけでできた部分式を、Program が評価したときと同じ値のリテラルにする。式に副作用はないので、
// 片方がリテラルの && / || も畳む（x && false → false）。!!x は x にする。型検査済みの式に使う。
// 書き換えたら true を返す
bool fold_constants(Expression& expression);

// 条件と、代入の右辺を畳む
bool fold_constants(Code& code);

// リテラルの bool なら、その値を指す
const bool* literal_boolean(const Expression& expression);

}  // namespace kodama::script
