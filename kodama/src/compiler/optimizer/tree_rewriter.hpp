#pragma once
#include <memory>
#include <vector>

#include "compiler/optimizer/optimizer.hpp"

namespace kodama {

// 木の書き換え規則の1つ。実行結果（葉の start / tick / halt の順序、根の Status、Blackboard への書き込み）を
// 変えない書き換えだけを行う。ノード名と Tracer に見える構造は変わってよい。
// 必ず止まるよう、書き換えるときは木を小さくする（ノードを減らすか、スクリプトの式を短くする）
class Rule {
 public:
  virtual ~Rule() = default;

  // node を書き換えたら true。呼ばれた時点で node の子孫は書き換え済み
  virtual bool apply(std::unique_ptr<ir::Node>& node) = 0;
};

// 入口のツリーに規則を適用するパス。葉から根へ（後順で）たどり、各ノードで
// どの規則も当てはまらなくなるまで適用する。親を見るときには子がもう簡約されているので、
// 規則は子が簡約済みとして書ける
class TreeRewriter final : public Pass {
 public:
  explicit TreeRewriter(std::vector<std::unique_ptr<Rule>> rules) : rules_(std::move(rules)) {}

  void run(ir::Module& module) override;

 private:
  void rewrite(std::unique_ptr<ir::Node>& node);

  std::vector<std::unique_ptr<Rule>> rules_;
};

}  // namespace kodama
