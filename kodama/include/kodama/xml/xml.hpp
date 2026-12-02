#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kodama::xml {

// ツリー定義に必要な分だけの XML: 要素・属性・コメント・<?...?>。テキストは空白のみ許す。
struct Element {
  std::string name;
  std::vector<std::pair<std::string, std::string>> attrs;
  std::vector<Element> children;
  int line = 0, col = 0;

  const std::string* attr(std::string_view key) const {
    for (auto& [k, v] : attrs)
      if (k == key) return &v;
    return nullptr;
  }
};

// 構文エラーは "file:line:col: ..." の Error を投げる
Element parse(std::string_view text, const std::string& filename);

}  // namespace kodama::xml
