#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "kodama/script/ast.hpp"

namespace kodama::script {

// text[index] の元ファイル上の位置が locations[index]（空なら 1 行目の index + 1 列とみなす）。
// 構文エラーは "file:line:col: ..." の Error を投げる。
std::shared_ptr<Code> parse_condition(std::string_view text, const std::string& file, const std::vector<Location>& locations = {});
std::shared_ptr<Code> parse_script(std::string_view text, const std::string& file, const std::vector<Location>& locations = {});

}  // namespace kodama::script
