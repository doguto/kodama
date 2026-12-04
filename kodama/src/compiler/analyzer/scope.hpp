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

// SubTree の呼び出し1回で、呼び出し先のキーを呼び出し側のキーに写す
struct Scope {
  // 呼び出しごとに非公開キーを分けるための接頭辞
  std::string prefix;

  // 呼び出し先のキー -> 属性に書かれた値（"{key}"・"{@key}"・リテラル）
  std::vector<std::pair<std::string, std::string>> arguments;

  bool autoremap = false;

  const ir::Signature* signature = nullptr;

  // 呼び出し先の展開済みの木のキーを、"{呼び出し側のキー}" かリテラルにする。
  // 根に求めるキー（"@key"）はそのまま、呼び出し先のさらに奥の非公開キーには接頭辞を重ねる
  std::string resolve(const std::string& key) const;
};

}  // namespace kodama::analyzer
