#pragma once
#include <functional>
#include <map>
#include <string>

#include "script/check/type.hpp"

namespace kodama::script {

struct VariableType {
  Type type = Type::Unknown;

  // 型が外から決まっている（<Variable> 宣言・既存スロット）。推論で変えない
  bool fixed = false;
};

// スクリプトが読み書きするキーの型
using Environment = std::map<std::string, VariableType, std::less<>>;

}  // namespace kodama::script
