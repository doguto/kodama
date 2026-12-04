#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "kodama/core/location.hpp"

namespace kodama::xml {

// ツリー定義に必要な分だけの XML: 要素・属性・コメント・<?...?>。テキストは空白のみ許す。
struct Element {
  std::string name;
  std::vector<std::pair<std::string, std::string>> attributes;

  // スクリプトのエラー位置を元ファイルに戻すため、attributes[index].second の各文字の元の位置を持つ
  std::vector<std::vector<Location>> value_positions;

  std::vector<Element> children;
  Location location;

  const std::string* get_attribute_value(std::string_view key) const {
    for (auto& [attribute_name, attribute_value] : attributes) {
      if (attribute_name == key) return &attribute_value;
    }

    return nullptr;
  }

  const std::vector<Location>* positions_of(std::string_view key) const {
    for (size_t index = 0; index < attributes.size(); index++)
      if (attributes[index].first == key) return &value_positions[index];
    return nullptr;
  }
};

// 構文エラーは "file:line:col: ..." の Error を投げる
// skip_text = true ならテキストを読み飛ばす（BT.CPP の TreeNodesModel の説明文など）
Element parse(std::string_view text, const std::string& filename, bool skip_text = false);

}  // namespace kodama::xml
