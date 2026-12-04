#pragma once
#include <map>
#include <string>

#include "compiler/analyzer/global_context.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// <Tree> 1本を受け持つ。中身の要素は NodeAnalyzer に任せる
class TreeAnalyzer {
 public:
  explicit TreeAnalyzer(GlobalContext& context) : context_(context) {}

  // existing_keys を渡すと入口として扱い、根に求めるキーと Blackboard にすでにあるキーを照らし合わせる
  ir::Tree analyze(const xml::Element& tree, const ir::KeyTypeTable* existing_keys);

  // ツリーを解析し、シグネチャと SubTree を展開した木を作る。結果は context.trees に残して使い回す
  const AnalyzedTree& analyze_tree(const xml::Element& tree);

 private:
  using KeyTable = std::map<std::string, ir::Signature::Key, std::less<>>;

  void check_entry(const ir::Signature& signature, KeyTable& keys, const ir::KeyTypeTable& existing_keys);

  GlobalContext& context_;
};

}  // namespace kodama::analyzer
