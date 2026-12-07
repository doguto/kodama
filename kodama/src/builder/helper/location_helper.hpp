#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "builder/parser/xml.hpp"
#include "kodama/core/location.hpp"

namespace kodama::builder {

// ファイル名を持たない Location なら空文字列を返す
std::string file_name_of(const Location& location);

// 属性がなければ空を返す
std::vector<Location> attribute_positions(const xml::Element& element, std::string_view key);

}  // namespace kodama::builder
