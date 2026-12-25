#pragma once
#include <cstdint>
#include <string>

#include "builder/parser/xml_element.hpp"
#include "kodama/core/status.hpp"

// 複数の要素に共通する属性の読み取り。誤りは fail する
namespace kodama::builder {

// ただ1つの必須の整数属性を読む。alternative は BT.CPP での属性名
int32_t read_parameter(const xml::Element& element, const std::string& name, const std::string& alternative);

// 属性 else。条件が偽のときの Status
Status read_otherwise(const xml::Element& element, Status default_status);

// Parallel / ParallelAll の属性の値を、1 から子の数までのしきい値にする。
// >0: その数, <0: 子の数 + 値 + 1 (-1 == 全部), 0: 既定値
int32_t resolve_threshold(const xml::Element& element, int32_t count, int32_t default_threshold);

}  // namespace kodama::builder
