#pragma once
#include <string>

#include "builder/ir.hpp"

namespace kodama::builder {

// 定義ファイルでのキーの書き方。"{key}" はキー、それ以外はリテラル。
// "@key" は根に求めるキーで、SubTree の引数にだけ書ける

inline const std::string at_message = "'@' can only be used in SubTree arguments";

inline bool is_key(const std::string& raw) { return raw.size() >= 2 && raw.front() == '{' && raw.back() == '}'; }

inline std::string strip_braces(const std::string& raw) { return raw.substr(1, raw.size() - 2); }

inline ir::Argument argument_of(const std::string& resolved) {
  if (is_key(resolved)) return {ir::Argument::Form::Key, strip_braces(resolved)};
  return {ir::Argument::Form::Literal, resolved};
}

inline bool is_root_key(const std::string& key) { return !key.empty() && key[0] == '@'; }

inline std::string strip_root_mark(const std::string& key) { return is_root_key(key) ? key.substr(1) : key; }

}  // namespace kodama::builder
