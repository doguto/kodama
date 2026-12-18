#pragma once
#include <string>

#include "builder/ir.hpp"

namespace kodama::builder {

// 定義ファイルでのキーの書き方。"{key}" はキー、それ以外はリテラル。
// "@key" は根に求めるキーで、SubTree の引数にだけ書ける

inline const std::string at_message = "'@' can only be used in SubTree arguments";

bool is_key(const std::string& raw);

std::string strip_braces(const std::string& raw);

ir::Argument argument_of(const std::string& resolved);

bool is_root_key(const std::string& key);

std::string strip_root_mark(const std::string& key);

// ReadonlyUse / Use を ir のポートに並べるときの名前。XML の属性名には '{' を書けないので、属性のポートと混ざらない
inline std::string use_port_name(const std::string& key) { return "{" + key + "}"; }

}  // namespace kodama::builder
