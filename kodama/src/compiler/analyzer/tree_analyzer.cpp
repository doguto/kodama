#include "compiler/analyzer/tree_analyzer.hpp"

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/key_type.hpp"
#include "compiler/analyzer/node_analyzer.hpp"
#include "compiler/analyzer/signature_builder.hpp"
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/analyzer/variable_analyzer.hpp"

namespace kodama::analyzer {

const AnalyzedTree& TreeAnalyzer::analyze(const xml::Element& tree) {
  const std::string& id = *tree.get_attribute_value("id");

  // すでに解析済みの Tree が GlobalContext に Cache されていればそれを使う
  if (auto found = context_.trees.find(id); found != context_.trees.end()) return found->second;

  context_.call_stack.push_back(id);

  TreeContext tree_context(context_);

  const xml::Element* body = nullptr;
  for (auto& child : tree.children) {
    if (child.name == "Variable") {
      // <Variable> を先頭に並べ、その後にノードを1つ置く
      if (body) fail(child, "<Variable> must come before the node of <Tree id=\"" + id + "\">");

      VariableAnalyzer(tree_context).analyze(child);
      continue;
    }

    if (body) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child node");

    body = &child;
  }
  if (!body) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child node");

  AnalyzedTree analyzed_tree;
  analyzed_tree.root = NodeAnalyzer(tree_context).analyze(*body);
  analyzed_tree.signature = SignatureBuilder(tree_context).build();

  // 自分のキーを先に入れ、埋め込んだ呼び出し先のキーで型を補う
  for (auto& [key, entry] : analyzed_tree.signature.keys) merge_key(analyzed_tree.keys, key, entry);
  for (auto& [key, entry] : analyzed_tree.signature.root_keys) merge_key(analyzed_tree.keys, "@" + key, entry);
  for (auto& [key, entry] : tree_context.inlined_keys) merge_key(analyzed_tree.keys, key, entry);

  analyzed_tree.variables = std::move(tree_context.variables);
  for (auto& variable : tree_context.inlined_variables) analyzed_tree.variables.push_back(std::move(variable));

  context_.call_stack.pop_back();
  return context_.trees.emplace(id, std::move(analyzed_tree)).first->second;
}

}  // namespace kodama::analyzer
