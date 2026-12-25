#pragma once
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

#include "kodama/core/location.hpp"
#include "builder/parser/xml_element.hpp"

// Analyzer が共通で使う検査とエラー
namespace kodama::builder {

// ツリーの中身に "@key" が書かれたときのエラー
inline constexpr const char* root_key_message = "'@' can only be used in SubTree arguments";

// "file:line:column: message" の Error を投げる
[[noreturn]] void fail(const Location& location, const std::string& message);
[[noreturn]] void fail(const xml::Element& element, const std::string& message);

[[noreturn]] void fail_unknown_attribute(const xml::Element& element, const std::string& attribute_name);

// 属性がなければ "<name> requires 'key'" で fail する
const std::string& require_attribute(const xml::Element& element, std::string_view key);

// keys 以外の属性をエラーにする
void check_attributes(const xml::Element& element, std::initializer_list<std::string_view> allowed_keys);

// 子がちょうど1つでなければ fail する
void require_only_child(const xml::Element& element);

// 子がなければ fail する。子の数を返す
int32_t require_children(const xml::Element& element);

// text 全体が整数でなければ nullopt
std::optional<int32_t> parse_integer(std::string_view text);

// 整数でなければ fail する
int32_t require_integer(const xml::Element& element, const std::string& attribute_name, const std::string& attribute_value);

}  // namespace kodama::builder
