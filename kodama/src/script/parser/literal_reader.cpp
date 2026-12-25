#include "script/parser/literal_reader.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>

#include "script/ast/boolean_literal.hpp"
#include "script/ast/float_literal.hpp"
#include "script/ast/integer_literal.hpp"
#include "script/ast/string_literal.hpp"

namespace kodama::script {

ExpressionPointer read_literal(const Location& location, const std::string& text, Type type) {
  const char* text_end = text.data() + text.size();

  int64_t integer_value = 0;
  auto [parsed_end, error_code] = std::from_chars(text.data(), text_end, integer_value);
  const bool is_integer = !text.empty() && error_code == std::errc() && parsed_end == text_end;

  char* end = nullptr;
  const double float_value = std::strtod(text.c_str(), &end);
  const bool is_float = !text.empty() && end == text_end;

  if (type == Type::Unknown) {
    if (text == "true" || text == "false") type = Type::Boolean;
    else if (is_integer) type = Type::Integer;
    else if (is_float) type = Type::Float;
    else type = Type::String;
  }

  switch (type) {
    case Type::Boolean: return std::make_shared<BooleanLiteral>(location, text == "true" || text == "1");
    case Type::Integer: return std::make_shared<IntegerLiteral>(location, integer_value);
    case Type::Float: return std::make_shared<FloatLiteral>(location, float_value);
    default: return std::make_shared<StringLiteral>(location, text);
  }
}

}  // namespace kodama::script
