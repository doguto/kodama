#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"
#include "script/fold.hpp"

namespace kodama::rules {

namespace {

// ほかのノードと共有していれば、複製してから書き換える
bool fold(std::shared_ptr<script::Code>& code) {
  if (code.use_count() == 1) return script::fold_constants(*code);

  auto folded = std::make_shared<script::Code>(*code);
  if (!script::fold_constants(*folded)) return false;

  code = std::move(folded);
  return true;
}

}  // namespace

bool FoldScriptConstants::apply(std::unique_ptr<ir::Node>& node) {
  if (auto* script = as<ir::Script>(*node)) return fold(script->code);

  if (auto* decorator = as<ir::Decorator>(*node); decorator && decorator->kind == Kind::Precondition) return fold(decorator->condition);

  if (auto* control = as<ir::Control>(*node); control && control->kind == Kind::Switch) {
    bool changed = false;
    for (auto& code : control->cases) changed |= fold(code);
    return changed;
  }

  return false;
}

}  // namespace kodama::rules
