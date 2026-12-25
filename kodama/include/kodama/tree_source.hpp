#pragma once
#include <string>
#include <string_view>

namespace kodama {

// 定義ファイル 1 つ分。file はエラーメッセージに出す名前
struct TreeSource {
  std::string_view text;
  std::string file = "<string>";
};

}  // namespace kodama
