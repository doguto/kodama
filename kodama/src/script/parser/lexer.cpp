#include "script/parser/lexer.hpp"

#include <charconv>
#include <cstdlib>

#include "kodama/core/status.hpp"

namespace kodama::script {

Location Lexer::location(size_t at) const {
  if (at < locations_.size()) return locations_[at];

  if (!locations_.empty()) {
    Location result = locations_.back();
    result.column += static_cast<int>(at - locations_.size() + 1);
    return result;
  }

  return {1, static_cast<int>(at) + 1, nullptr};
}

void Lexer::fail(size_t at, const std::string& message) const {
  Location where = location(at);
  throw Error(file_ + ":" + std::to_string(where.line) + ":" + std::to_string(where.column) + ": " + message);
}

void Lexer::next() {
  while (whitespace_at(position_)) position_++;

  token_ = Token{};
  token_.at = position_;
  if (!has(position_)) return;

  const char character = text_[position_];

  if (identifier_starts_at(position_)) {
    read_identifier();
    return;
  }

  if (is_digit(character) || (character == '.' && digit_at(position_ + 1))) {
    read_number();
    return;
  }

  if (character == '\'' || character == '"') {
    read_string(character);
    return;
  }

  static const char* operators[] = {
      ":=", "+=", "-=", "*=", "/=", "==", "!=", "<=", ">=", "&&", "||",
      "=", "+", "-", "*", "/", "%", "<", ">", "!", "?", ":",
      "(", ")", ";", ","};

  for (const char* candidate : operators) {
    std::string_view operator_text(candidate);
    if (text_.substr(position_, operator_text.size()) == operator_text) {
      token_.kind = TokenKind::Punctuation;
      token_.text = std::string(operator_text);
      position_ += operator_text.size();
      return;
    }
  }

  fail(position_, std::string("unexpected character '") + character + "'");
}

void Lexer::read_identifier() {
  size_t begin = position_;
  while (has(position_) && is_identifier_character(text_[position_])) position_++;

  token_.text = std::string(text_.substr(begin, position_ - begin));

  if (token_.text == "true") token_.kind = TokenKind::True;
  else if (token_.text == "false") token_.kind = TokenKind::False;
  else token_.kind = TokenKind::Identifier;
}

void Lexer::read_number() {
  size_t begin = position_;
  bool real = false;

  while (digit_at(position_)) position_++;

  if (has(position_) && text_[position_] == '.') {
    real = true;
    position_++;
    while (digit_at(position_)) position_++;
  }

  if (has(position_) && (text_[position_] == 'e' || text_[position_] == 'E')) {
    real = true;
    position_++;
    if (has(position_) && (text_[position_] == '+' || text_[position_] == '-')) position_++;

    size_t exponent_begin = position_;
    while (digit_at(position_)) position_++;
    if (exponent_begin == position_) fail(begin, "bad number");
  }

  std::string number_text(text_.substr(begin, position_ - begin));
  if (has(position_) && is_identifier_character(text_[position_])) fail(begin, "bad number");

  if (real) {
    token_.kind = TokenKind::Float;
    token_.number = std::strtod(number_text.c_str(), nullptr);
  } else {
    token_.kind = TokenKind::Integer;
    auto [parsed_end, error_code] = std::from_chars(number_text.data(), number_text.data() + number_text.size(), token_.integer);
    if (error_code != std::errc()) fail(begin, "integer out of range");
  }

  token_.text = number_text;
}

void Lexer::read_string(char quote) {
  size_t begin = position_++;

  std::string out;
  while (has(position_) && text_[position_] != quote) out += text_[position_++];
  if (!has(position_)) fail(begin, "unterminated string");
  position_++;

  token_.kind = TokenKind::String;
  token_.text = std::move(out);
}

}  // namespace kodama::script
