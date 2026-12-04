#pragma once
#include <memory>
#include <string>

namespace kodama {

// 定義ファイル上の位置
struct Location {
  int line = 0, column = 0;

  // 定義ファイルの名前。ファイルを読まずに作った位置では nullptr
  std::shared_ptr<const std::string> file;
};

// "file:line:column"
inline std::string to_string(const Location& location) {
  std::string out = location.file ? *location.file + ":" : "";
  return out + std::to_string(location.line) + ":" + std::to_string(location.column);
}

}  // namespace kodama
