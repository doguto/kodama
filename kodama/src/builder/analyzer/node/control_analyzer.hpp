#pragma once
#include <memory>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/control.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

// Sequence / Fallback / Parallel など、子を複数持つ組み込みの制御ノード
class ControlAnalyzer {
 public:
  explicit ControlAnalyzer(TreeContext& context) : context_(context) {}

  // 属性の無いもの
  std::unique_ptr<ir::Node> analyze(const xml::Element& element, ir::ControlKind kind) const;

  // <Parallel success_count failure_count>
  std::unique_ptr<ir::Node> analyze_parallel(const xml::Element& element) const;

  // <ParallelAll max_failures>
  std::unique_ptr<ir::Node> analyze_parallel_all(const xml::Element& element) const;

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
