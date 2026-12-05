#pragma once
#include <memory>

#include "script/ast.hpp"

namespace kodama::builder {

// リテラルだけでできた部分式を、実行時に評価したときと同じ値のリテラルにする。式に副作用はないので、
// 片方がリテラルの && / || も畳む（x && false → false）。!!x は x にする。型検査済みの式に使う。
// 書き換えたら true を返す
class ScriptFoldOptimizer {
 public:
  bool optimize(script::Expression& expression) const;

  // 条件と、代入の右辺を畳む。ほかのノードと共有していれば複製してから畳む
  bool optimize(std::shared_ptr<script::Code>& code) const;
};

// リテラルの bool なら、その値を指す
const bool* literal_boolean(const script::Expression& expression);

}  // namespace kodama::builder
