#pragma once
#include <memory>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/decorator.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

// Inverter / Repeat / Timeout など、子を1つ持つ組み込みのデコレータ
class DecoratorAnalyzer {
 public:
  explicit DecoratorAnalyzer(TreeContext& context) : context_(context) {}

  // 属性の無いもの
  std::unique_ptr<ir::Node> analyze(const xml::Element& element, ir::DecoratorKind kind) const;

  std::unique_ptr<ir::Node> analyze_repeat(const xml::Element& element) const;
  std::unique_ptr<ir::Node> analyze_retry(const xml::Element& element) const;
  std::unique_ptr<ir::Node> analyze_timeout(const xml::Element& element) const;
  std::unique_ptr<ir::Node> analyze_delay(const xml::Element& element) const;

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
