#pragma once
#include <memory>
#include <string>

#include "compiler/analyzer/scope.hpp"
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// <Script code> と <Condition if>
class ScriptAnalyzer {
 public:
  explicit ScriptAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element, const Scope& scope, const std::string& name);

 private:
  TreeContext& context_;
};

}  // namespace kodama::analyzer
