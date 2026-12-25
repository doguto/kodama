#pragma once
#include "builder/analyzer/global_context.hpp"
#include "builder/parser/xml_parser.hpp"

namespace kodama::builder {

// <Tree> 1本を受け持つ。中身の要素は NodeAnalyzer に任せる
class TreeAnalyzer {
 public:
  explicit TreeAnalyzer(GlobalContext& context) : context_(context) {}

  // ツリーを解析し、シグネチャと SubTree を展開した木を作る。結果は context.trees に残して使い回す
  const AnalyzedTree& analyze(const xml::Element& tree_element) const;

 private:
  GlobalContext& context_;
};

}  // namespace kodama::builder
