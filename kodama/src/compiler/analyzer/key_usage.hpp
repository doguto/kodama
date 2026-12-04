#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "compiler/ir.hpp"
#include "kodama/core/location.hpp"
#include "script/ast.hpp"

namespace kodama::analyzer {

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

  // 指す先のスクリプトは、ノードを組み立てた側が生かしておく
  std::vector<const script::Code*> codes;

  std::map<std::string, ir::Signature::Key, std::less<>> root_keys;
};

}  // namespace kodama::analyzer
