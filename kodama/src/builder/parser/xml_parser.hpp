#pragma once
#include <string>
#include <string_view>

#include "builder/parser/xml_element.hpp"

namespace kodama::xml {

// 構文エラーは "file:line:col: ..." の Error を投げる
// skip_text = true ならテキストを読み飛ばす（BT.CPP の TreeNodesModel の説明文など）
Element parse(std::string_view text, const std::string& filename, bool skip_text = false);

}  // namespace kodama::xml
