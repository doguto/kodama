#pragma once
#include <string>
#include <utility>
#include <vector>

namespace kodama::builder::ir {

// ポートに書かれた値。キーかリテラル
struct Argument {
  enum class Form { Key, Literal } form;
  std::string text;
};

using Ports = std::vector<std::pair<std::string, Argument>>;

}  // namespace kodama::builder::ir
