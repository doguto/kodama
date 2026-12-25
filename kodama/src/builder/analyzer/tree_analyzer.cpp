#include "builder/analyzer/tree_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/key_type.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/analyzer/signature_builder.hpp"
#include "builder/analyzer/tree_context.hpp"
#include "builder/analyzer/variable_analyzer.hpp"

namespace kodama::builder {

const AnalyzedTree& TreeAnalyzer::analyze(const xml::Element& tree_element) const {
  const std::string& id = *tree_element.get_attribute_value("id");

  // すでに解析済みの Tree が GlobalContext に Cache されていればそれを使う
  if (const auto found = context_.trees.find(id); found != context_.trees.end()) return found->second;

  // 無限再帰呼び出しを確認するため、解析中の Tree を stack に積んでおく
  context_.call_stack.push_back(id);

  TreeContext tree_context(context_);

  const xml::Element* body_element = nullptr;
  for (auto& child_element : tree_element.children) {
    if (child_element.name == "Variable") {
      // <Variable> を先頭に並べ、その後にノードを1つ置く
      if (body_element) fail(child_element, "<Variable> must come before the node of <Tree id=\"" + id + "\">");

      VariableAnalyzer(tree_context).analyze(child_element);
      continue;
    }

    if (body_element) fail(tree_element, "<Tree id=\"" + id + "\"> must have exactly one child node");

    body_element = &child_element;
  }
  if (!body_element) fail(tree_element, "<Tree id=\"" + id + "\"> must have exactly one child node");

  AnalyzedTree analyzed_tree;
  analyzed_tree.root = NodeAnalyzer(tree_context).analyze(*body_element);
  analyzed_tree.signature = SignatureBuilder(tree_context).build();

  // 自分のキーを先に入れ、埋め込んだ呼び出し先のキーで型を補う
  for (auto& [key, entry] : analyzed_tree.signature.keys) merge_key(analyzed_tree.keys, key, entry);
  for (auto& [key, entry] : analyzed_tree.signature.root_keys) merge_key(analyzed_tree.keys, "@" + key, entry);
  for (auto& [key, entry] : tree_context.inlined_keys) merge_key(analyzed_tree.keys, key, entry);

  analyzed_tree.variables = std::move(tree_context.variables);
  for (auto& variable : tree_context.inlined_variables) {
    analyzed_tree.variables.push_back(std::move(variable));
  }

  context_.call_stack.pop_back();
  return context_.trees.emplace(id, std::move(analyzed_tree)).first->second;
}

}  // namespace kodama::builder
