#pragma once
#include <string>
#include <utility>
#include <vector>

#include "compiler/ir.hpp"

namespace kodama::analyzer {

inline const std::string at_message = "'@' can only be used in SubTree arguments";

inline bool is_key(const std::string& raw) { return raw.size() >= 2 && raw.front() == '{' && raw.back() == '}'; }

inline std::string strip_braces(const std::string& raw) { return raw.substr(1, raw.size() - 2); }

inline ir::Argument argument_of(const std::string& resolved) {
  if (is_key(resolved)) return {ir::Argument::Form::Key, strip_braces(resolved)};
  return {ir::Argument::Form::Literal, resolved};
}

// SubTree の呼び出しごとのキー解決
struct Scope {
  const Scope* parent = nullptr;

  // 呼び出しごとに非公開キーを分けるための接頭辞（根は空）
  std::string prefix;

  // 内側のキー -> 解決済みの値
  std::vector<std::pair<std::string, std::string>> arguments;

  bool autoremap = false;

  // 展開中のツリーのシグネチャ。リテラルの引数をキーの型で読むのに使う
  const ir::Signature* signature = nullptr;

  std::string resolve(const std::string& key) const;

  // "{key}" ならキーを解決、それ以外はリテラルのまま
  std::string value(const std::string& raw) const;
};

}  // namespace kodama::analyzer
