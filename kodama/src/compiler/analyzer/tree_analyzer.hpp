#pragma once
#include "compiler/analyzer/expansion.hpp"
#include "compiler/analyzer/global_context.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// <Tree> 1本を受け持つ。中身の要素は NodeAnalyzer に任せる
class TreeAnalyzer {
 public:
  explicit TreeAnalyzer(GlobalContext& context) : context_(context) {}

  // シグネチャを作ってから SubTree を展開する。
  // existing_keys を渡すと入口として扱い、根に求めるキーと Blackboard にすでにあるキーを照らし合わせる
  ir::Tree analyze(const xml::Element& tree, const ir::KeyTypeTable* existing_keys);

  // SubTree の中には入らずにツリーを検査し、シグネチャを作る。
  // 呼び出し先は SubTree に当たったときに解析し、結果は context.trees に残して使い回す
  const TreeInfo& analyze_signature(const xml::Element& tree);

 private:

  ir::Tree expand(const xml::Element& tree, const TreeInfo& info, const ir::KeyTypeTable* existing_keys);

  void check_entry(const TreeInfo& info, Expansion& expansion, const ir::KeyTypeTable& existing_keys);

  GlobalContext& context_;
};

}  // namespace kodama::analyzer
