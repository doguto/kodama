#pragma once
#include <cstdint>
#include <string_view>

#include "compiler/analyzer/source_file.hpp"
#include "kodama/detail/tree/kind.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// 組み込みの制御ノード・デコレータの属性の決まり
struct ControlSpecification {
  Kind kind;

  // 整数パラメータの属性名（無ければ nullptr）
  const char* first_parameter;
  const char* second_parameter;

  bool first_required;
  int32_t first_default, second_default;

  // BT.CPP での属性名
  const char* first_alternative = nullptr;
};

// 組み込みでないタグなら nullptr
const ControlSpecification* control_specification(std::string_view tag);

struct ControlParameters {
  int32_t first;
  int32_t second;
};

// 整数パラメータの属性を読む。それ以外の属性（name を除く）はエラー
ControlParameters read_parameters(const SourceFile& source, const xml::Element& element, const ControlSpecification& specification);

}  // namespace kodama::analyzer
