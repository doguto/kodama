#pragma once
#include <memory>

#include "builder/ir.hpp"
#include "script/ast.hpp"

namespace kodama::builder {

// リテラルだけでできた部分式を、実行時に評価したときと同じ値のリテラルにする。式に副作用はないので、
// 片方がリテラルの && / || も畳む（x && false → false）。!!x は x にする。型検査済みの式に使う。
// Script の代入の右辺と、If / While / IfElse / Switch の条件を畳む。書き換えたら true を返す
class ScriptFoldOptimizer {
 public:
  bool optimize(std::unique_ptr<ir::Node>& node) const;

  bool optimize(script::Expression& expression) const;

  // 代入の右辺を畳む
  bool optimize(std::vector<script::Statement>& statements) const;
};

// リテラルの bool なら、その値を指す
const bool* literal_boolean(const script::Expression& expression);

}  // namespace kodama::builder
