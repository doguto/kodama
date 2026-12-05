#pragma once
#include <memory>

#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"

namespace kodama::optimizer {

// Switch 以外の制御ノード。Sequence 系・Fallback 系は次の順に組み立て直す
//   1. 同じ種類の入れ子を平らにする: Sequence(a, Sequence(b, c)) → Sequence(a, b, c)。
//      種類の違う入れ子（Sequence の中の SequenceWithMemory など）は再開位置の扱いが違うので平らにしない
//   2. 定数の子を消す。続行の定数（Sequence なら Success）は何もしない子で、止める定数より後ろの子には届かない。
//      止める定数は SequenceWithMemory の再開位置になるので残す。子がなくなれば続行の定数
//   3. 隣り合う <Condition> を1つにする: Sequence 系は &&、Fallback 系は ||。
//      条件は副作用がなく、&& / || は短絡評価なので、評価する条件と結果は同じ。
//      SequenceWithMemory は失敗した子から再開するので対象外
//   4. 子が1つなら外す（子の結果をそのまま返す）
// Parallel / ParallelAll は、閾値が成功・失敗とも 1 で子が1つのときだけ外す
class ControlOptimizer {
 public:
  explicit ControlOptimizer(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<ir::Node> rebuild(std::unique_ptr<ir::Control> node) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::optimizer
