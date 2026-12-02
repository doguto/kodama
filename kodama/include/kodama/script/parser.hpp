#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "kodama/script/ast.hpp"

namespace kodama::script {

// text[k] の元ファイル上の位置が locs[k]（空なら 1 行目の k+1 列とみなす）。
// 構文エラーは "file:line:col: ..." の Error を投げる。
std::shared_ptr<Code> parse_condition(std::string_view text, const std::string& file, const std::vector<Loc>& locs = {});
std::shared_ptr<Code> parse_script(std::string_view text, const std::string& file, const std::vector<Loc>& locs = {});

}  // namespace kodama::script
