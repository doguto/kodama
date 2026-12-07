#pragma once
#include <memory>

#include "builder/ir.hpp"
#include "script/ast.hpp"

namespace kodama::builder {

// Script の代入の右辺と、If / While / IfElse / Switch の条件を畳む。
// リテラルだけでできた部分式を、実行時に評価したときと同じ値のリテラルにする。式に副作用はないので、
// 片方がリテラルの && / || も畳む（x && false → false）。!!x は x にする。型検査済みの式に使う
class ScriptFoldOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;

 private:
  bool fold(script::Expression& expression) const;
};

}  // namespace kodama::builder
