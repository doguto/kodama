#pragma once
#include <memory>
#include <vector>

#include "compiler/catalog.hpp"
#include "compiler/optimizer/tree_rewriter.hpp"

// 木の書き換え規則。どれも実行結果を変えない理由をクラスの説明に書く。
// 規則を足すときは、このファイルに宣言を、rules/ に実装を置き、standard_rules() に加える
namespace kodama::rules {

// --- 定数

// 組み込みの AlwaysSuccess / AlwaysFailure を、リテラルの <Condition> にする。
// どちらも副作用がなく、同じ Status を返す純粋な葉なので、以降の規則は定数の葉をこの1つの形で扱える
class CanonicalizeConstantLeaves final : public Rule {
 public:
  explicit CanonicalizeConstantLeaves(const NodeCatalog& catalog) : catalog_(catalog) {}
  bool apply(std::unique_ptr<ir::Node>& node) override;

 private:
  const NodeCatalog& catalog_;
};

// <Script>・<Condition>・Precondition の条件・Switch の case の式で、リテラルだけの部分を畳む。
// SubTree の引数にリテラルを渡すと、呼び出し先の変数はリテラルになるので、ここで条件が定数になる。
// 値は Program の評価と同じ規則で計算する（script/fold.hpp）
class FoldScriptConstants final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// 子を実行するかが構築時に決まるノードを畳む
//   Precondition(true, x) → x、Precondition(false, x) → else の定数
//   Switch: 偽が定数の case は子ごと消し、真が定数の case はその子を default にして後ろを消す。case がなくなれば default
//   Timeout(<=0, x) → Failure の定数（子を実行せずに Failure を返す）
class FoldConstantBranches final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// --- デコレータ

// 結果をそのまま返すデコレータを外す
//   Repeat(1) / Retry(1): 子を1回だけ実行し、その結果を返す
//   Delay(<=0): 待たずに子を実行する
class RemoveTransparentDecorators final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// Inverter・ForceSuccess・ForceFailure の連なりを1つにまとめる。どれも Success / Failure の付け替えで、
// 合成も付け替えになる。恒等なら両方外す: Inverter(Inverter(x)) → x、Inverter(ForceSuccess(x)) → ForceFailure(x)
class FuseStatusDecorators final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// <Condition> は副作用がなく Running を返さないので、上の付け替えを条件に含める
//   Inverter(Condition(c)) → Condition(!c)、ForceSuccess(Condition(c)) → Success の定数
class FoldDecoratorIntoCondition final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// --- Sequence 系・Fallback 系

// 定数の子を消す。続行の定数（Sequence なら Success）は何もしない子で、止める定数より後ろの子には届かない。
// 止める定数は SequenceWithMemory の再開位置になるので残す。子がなくなれば続行の定数
class PruneConstantChildren final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// 隣り合う <Condition> を1つにまとめる: Sequence 系は &&、Fallback 系は ||。
// 条件は副作用がなく、&& / || は短絡評価なので、評価する条件と結果は同じ。
// SequenceWithMemory は失敗した子から再開するので対象外
class MergeConditions final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// 同じ種類の入れ子を平らにする: Sequence(a, Sequence(b, c)) → Sequence(a, b, c)。
// SubTree の展開でよくできる。Sequence・SequenceWithMemory・Fallback・Reactive 系が対象。
// 種類の違う入れ子（Sequence の中の SequenceWithMemory など）は再開位置の扱いが違うので平らにしない
class FlattenNestedControls final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// 子が1つの制御ノードを外す。Sequence 系・Fallback 系は子の結果をそのまま返す。
// Parallel / ParallelAll は閾値が成功・失敗とも 1 のときだけ外せる
class CollapseSingleChild final : public Rule {
 public:
  bool apply(std::unique_ptr<ir::Node>& node) override;
};

// TreeBuilder が使う規則の一覧
std::vector<std::unique_ptr<Rule>> standard_rules(const NodeCatalog& catalog);

}  // namespace kodama::rules
