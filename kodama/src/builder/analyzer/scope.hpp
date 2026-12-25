#pragma once
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/signature.hpp"

namespace kodama::builder {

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

}  // namespace kodama::builder
