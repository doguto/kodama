#pragma once
#include <memory>
#include <string>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::builder {

// <Precondition if else>。<If if> は else="Success" の Precondition にする
class PreconditionAnalyzer {
 public:
  explicit PreconditionAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element, const std::string& name);

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
