#pragma once
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// <Tree> 直下の <Variable name type initial_value>
class VariableAnalyzer {
 public:
  explicit VariableAnalyzer(TreeContext& context) : context_(context) {}

  // 読んだ変数は context.variables に加える
  void analyze(const xml::Element& element);

 private:
  TreeContext& context_;
};

}  // namespace kodama::analyzer
