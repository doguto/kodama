#pragma once
#include <map>
#include <string>
#include <vector>

#include "builder/analyzer/global_context.hpp"
#include "builder/analyzer/key_usage.hpp"
#include "builder/ir/signature.hpp"
#include "builder/ir/variable_declaration.hpp"

namespace kodama::builder {

// ツリー1本を解析するあいだ、各 Analyzer が共有するもの
struct TreeContext {
  explicit TreeContext(GlobalContext& global) : global(global) {}

  GlobalContext& global;

  // このツリー自身のキーの使われ方と <Variable>。シグネチャの材料になる
  KeyUsage usage;
  std::vector<ir::VariableDeclaration> variables;

  // Tree の id ごとの呼び出し回数。非公開キーの接頭辞に使う
  std::map<std::string, int> calls;

  // 埋め込んだ呼び出し先のキーと、非公開キーになった呼び出し先の変数
  std::map<std::string, ir::Signature::Key, std::less<>> inlined_keys;
  std::vector<ir::VariableDeclaration> inlined_variables;
};

}  // namespace kodama::builder
