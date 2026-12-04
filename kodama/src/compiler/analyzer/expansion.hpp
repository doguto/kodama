#pragma once
#include <map>
#include <string>
#include <vector>

#include "compiler/analyzer/global_context.hpp"
#include "compiler/analyzer/scope.hpp"
#include "compiler/ir.hpp"

namespace kodama::analyzer {

// SubTree を展開しているあいだだけ持つ状態
struct Expansion {
  // 呼び出し先のキーと変数を、展開後の名前で集める
  void bind(const Scope& scope, const TreeInfo& callee);

  // Tree の id ごとの呼び出し回数。非公開キーの接頭辞に使う
  std::map<std::string, int> calls;

  std::map<std::string, ir::Signature::Key, std::less<>> keys;
  std::vector<ir::Variable> variables;
};

}  // namespace kodama::analyzer
