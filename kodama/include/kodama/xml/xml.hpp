#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kodama::xml {

// ツリー定義に必要な分だけの XML: 要素・属性・コメント・<?...?>。テキストは空白のみ許す。
struct Pos {
  int line = 0, col = 0;
};

struct Element {
  std::string name;
  std::vector<std::pair<std::string, std::string>> attrs;
  std::vector<std::vector<Pos>> value_pos;  // attrs[k].second の各文字の元の位置
  std::vector<Element> children;
  int line = 0, col = 0;

  const std::string* attr(std::string_view key) const {
    for (auto& [k, v] : attrs)
      if (k == key) return &v;
    return nullptr;
  }
  const std::vector<Pos>* pos_of(std::string_view key) const {
    for (size_t k = 0; k < attrs.size(); k++)
      if (attrs[k].first == key) return &value_pos[k];
    return nullptr;
  }
};

// 構文エラーは "file:line:col: ..." の Error を投げる
// skip_text = true ならテキストを読み飛ばす（BT.CPP の TreeNodesModel の説明文など）
Element parse(std::string_view text, const std::string& filename, bool skip_text = false);

}  // namespace kodama::xml
