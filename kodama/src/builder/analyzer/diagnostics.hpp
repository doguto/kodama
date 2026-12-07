#pragma once
#include <initializer_list>
#include <string>
#include <string_view>

#include "kodama/core/location.hpp"
#include "builder/parser/xml.hpp"

namespace kodama::builder {

// "file:line:column: message" の Error を投げる
[[noreturn]] void fail(const Location& location, const std::string& message);
[[noreturn]] void fail(const xml::Element& element, const std::string& message);

// 属性がなければ "<name> requires 'key'" で fail する
const std::string& require_attribute(const xml::Element& element, std::string_view key);

// keys 以外の属性をエラーにする
void check_attributes(const xml::Element& element, std::initializer_list<std::string_view> allowed_keys);

}  // namespace kodama::builder
