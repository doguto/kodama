#pragma once
#include "builder/analyzer/tree_context.hpp"
#include "builder/parser/xml_parser.hpp"

namespace kodama::builder {

// <Tree> 直下の <Variable name type initial_value>
class VariableAnalyzer {
 public:
  explicit VariableAnalyzer(TreeContext& context) : context_(context) {}

  // 読んだ変数は context.variables に加える
  void analyze(const xml::Element& element);

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
