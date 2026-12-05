#pragma once
#include <initializer_list>
#include <string>
#include <string_view>

#include "kodama/core/location.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// "file:line:column: message" の Error を投げる
[[noreturn]] void fail(const Location& location, const std::string& message);
[[noreturn]] void fail(const xml::Element& element, const std::string& message);

// name と keys 以外の属性をエラーにする
void allow_attributes(const xml::Element& element, std::initializer_list<std::string_view> keys);

}  // namespace kodama::analyzer
