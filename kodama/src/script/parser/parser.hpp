#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "script/ast/expression.hpp"
#include "script/ast/statement.hpp"

namespace kodama::script {

// text[index] の元ファイル上の位置が locations[index]（空なら 1 行目の index + 1 列とみなす）。
// 構文エラーは "file:line:col: ..." の Error を投げる。
ExpressionPointer parse_condition(std::string_view text, const std::string& file, const std::vector<Location>& locations = {});
std::vector<Statement> parse_statements(std::string_view text, const std::string& file, const std::vector<Location>& locations = {});

}  // namespace kodama::script
