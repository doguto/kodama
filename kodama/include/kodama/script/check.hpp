#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "kodama/script/ast.hpp"

namespace kodama::script {

struct VariableType {
  Type type = Type::Unknown;

  // 型が外から決まっている（<Variable> 宣言・既存スロット）。推論で変えない
  bool fixed = false;
};

using Environment = std::map<std::string, VariableType, std::less<>>;

// 代入から変数の型を不動点まで推論し、すべての式と代入を型検査する。
//   final = false（定義ファイル読み込み時）: 型の決まらない変数は葉のポート由来かもしれないので保留
//   final = true （Tree 生成時）: 型の決まらない変数はエラー
// 推論では int に double を代入すると double に広げる。それ以外の食い違いはエラー。
void infer(const std::vector<const Code*>& codes, Environment& environment, bool final);

// 検査済みの前提
Type type_of(const Expression& expression, const Environment& environment);

// 読み書きとも訪れる
void collect_variables(const Code& code, const std::function<void(const std::string&)>& visit);

}  // namespace kodama::script
