#pragma once
#include <memory>
#include <string>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir.hpp"
#include "builder/parser/xml.hpp"

namespace kodama::builder {

// <Script code> と <Condition if>
class ScriptAnalyzer {
 public:
  explicit ScriptAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element) const;

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
