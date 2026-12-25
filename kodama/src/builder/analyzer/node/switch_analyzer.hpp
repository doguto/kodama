#pragma once
#include <memory>
#include <string_view>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

// <Switch variable case_1 ...> と、case の数を名前に書く <SwitchN>。子は case ごと + default
class SwitchAnalyzer {
 public:
  explicit SwitchAnalyzer(TreeContext& context) : context_(context) {}

  // Switch か SwitchN（N は数字）。SwitchLight など、Switch で始まる登録ノードは含めない
  static bool is_switch(std::string_view name);

  std::unique_ptr<ir::Node> analyze(const xml::Element& element) const;

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
