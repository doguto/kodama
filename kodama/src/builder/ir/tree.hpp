#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/node.hpp"
#include "builder/ir/variable_declaration.hpp"
#include "kodama/blackboard/slot.hpp"
#include "script/check/environment.hpp"

namespace kodama::builder::ir {

using KeyTypeTable = std::map<std::string, const SlotType*, std::less<>>;

// 入口のツリー。Optimizer と Generator はこれだけを扱う
struct Tree {
  // SubTree は展開済み
  std::unique_ptr<Node> root;

  // 非公開キーになった呼び出し先の変数を、付け替えた名前で含む
  std::vector<VariableDeclaration> variables;

  // 展開後のすべてのキーの C++ の型
  KeyTypeTable keys;

  // スクリプトが読み書きするキーの型
  script::Environment environment;

  // SlotLayoutOptimizer が設定する。まとめて確保するキーの並び
  std::vector<std::pair<std::string, const SlotType*>> slot_layout;
};

}  // namespace kodama::builder::ir
