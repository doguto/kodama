#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "builder/ir/signature.hpp"
#include "kodama/core/location.hpp"
#include "script/ast/expression.hpp"
#include "script/ast/statement.hpp"
#include "script/check/type.hpp"

namespace kodama::builder {

// ポートか SubTree の引数が、C++ の型の決まったキーを使う箇所。型が nullptr なら未登録の種別のポート
struct KeyUse {
  std::string key;
  const SlotType* type;
  Location location;
};

// SubTree の引数が、スクリプトの型だけが決まったキーを使う箇所
struct ScriptUse {
  std::string key;
  script::Type type;
  Location location;
};

// 1本のツリーを辿るあいだに集めた、キーの使われ方。シグネチャの材料になる
struct KeyUsage {
  std::vector<KeyUse> key_uses;
  std::vector<ScriptUse> script_uses;
  std::set<std::string, std::less<>> written;

  std::vector<script::ExpressionPointer> conditions;
  std::vector<script::Statement> statements;

  std::map<std::string, ir::Signature::Key, std::less<>> root_keys;
};

}  // namespace kodama::builder
