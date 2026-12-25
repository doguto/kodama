#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// Script の代入の右辺と、If / While / IfElse / Switch の条件を畳む。
// リテラルだけでできた部分式は、実行時と同じ式の木（script::evaluate_literals）で計算してリテラルにする。式に副作用はないので、
// 片方がリテラルの && / || も畳む（x && false → false）。!!x は x にする。型検査済みの式に使う
class ScriptFoldOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder
