#pragma once
#include <memory>
#include <string>

#include "compiler/analyzer/control_specification.hpp"
#include "compiler/analyzer/scope.hpp"
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// Sequence / Fallback / Parallel など、子を複数持つ組み込みの制御ノード
class ControlAnalyzer {
 public:
  explicit ControlAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(
      const xml::Element& element, const ControlSpecification& specification, const Scope& scope, const std::string& path, const std::string& name);

 private:
  TreeContext& context_;
};

}  // namespace kodama::analyzer
