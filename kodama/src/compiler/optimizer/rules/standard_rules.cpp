#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

std::vector<std::unique_ptr<Rule>> standard_rules(const NodeCatalog& catalog) {
  std::vector<std::unique_ptr<Rule>> rules;

  // 定数を見つける規則を先に置き、同じノードで続く規則がその結果を使えるようにする
  rules.push_back(std::make_unique<CanonicalizeConstantLeaves>(catalog));
  rules.push_back(std::make_unique<FoldScriptConstants>());
  rules.push_back(std::make_unique<FoldConstantBranches>());

  rules.push_back(std::make_unique<RemoveTransparentDecorators>());
  rules.push_back(std::make_unique<FuseStatusDecorators>());
  rules.push_back(std::make_unique<FoldDecoratorIntoCondition>());

  rules.push_back(std::make_unique<PruneConstantChildren>());
  rules.push_back(std::make_unique<FlattenNestedControls>());
  rules.push_back(std::make_unique<MergeConditions>());
  rules.push_back(std::make_unique<CollapseSingleChild>());

  return rules;
}

}  // namespace kodama::rules
