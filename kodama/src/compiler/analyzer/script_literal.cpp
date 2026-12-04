#include "compiler/analyzer/script_literal.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>

namespace kodama::analyzer {

void make_literal(script::Expression& expression, const std::string& text, script::Type type) {
  expression.operation = script::Operation::Literal;
  expression.text.clear();

  const char* text_end = text.data() + text.size();
  int64_t integer_value = 0;
  auto [parsed_end, error_code] = std::from_chars(text.data(), text_end, integer_value);
  const bool is_integer = !text.empty() && error_code == std::errc() && parsed_end == text_end;
  char* end = nullptr;
  double double_value = std::strtod(text.c_str(), &end);
  const bool is_float = !text.empty() && end == text_end;

  if (type == script::Type::Unknown) {
    if (text == "true" || text == "false") type = script::Type::Boolean;
    else if (is_integer) type = script::Type::Integer;
    else if (is_float) type = script::Type::Float;
    else type = script::Type::String;
  }

  expression.literal_type = type;
  switch (type) {
    case script::Type::Boolean: expression.boolean = text == "true" || text == "1"; break;
    case script::Type::Integer: expression.integer = integer_value; break;
    case script::Type::Float: expression.number = double_value; break;
    default: expression.text = text; break;
  }
}

}  // namespace kodama::analyzer
