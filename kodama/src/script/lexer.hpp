#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "kodama/core/location.hpp"

namespace kodama::script {

enum class TokenKind : uint8_t { End, Identifier, Integer, Float, String, True, False, Punctuation };

struct Token {
  TokenKind kind = TokenKind::End;
  std::string text;
  int64_t integer = 0;
  double number = 0;
  size_t at = 0;
};

// text[index] の元ファイル上の位置が locations[index]（空なら 1 行目の index + 1 列とみなす）
class Lexer {
 public:
  Lexer(std::string_view text, const std::string& file, const std::vector<Location>& locations)
      : text_(text), file_(file), locations_(locations) {
    next();
  }

  const Token& token() const { return token_; }

  void next();

  bool is(std::string_view punctuation) const { return token_.kind == TokenKind::Punctuation && token_.text == punctuation; }

  Location location(size_t at) const;

  // "file:line:col: ..." の Error を投げる
  [[noreturn]] void fail(size_t at, const std::string& message) const;

 private:
  static bool is_digit(char character) { return character >= '0' && character <= '9'; }

  static bool is_identifier_start(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || character == '_' || character == '@';
  }

  static bool is_identifier_character(char character) { return is_identifier_start(character) || is_digit(character); }

  bool has(size_t position) const { return position < text_.size(); }

  bool digit_at(size_t position) const { return has(position) && is_digit(text_[position]); }

  bool whitespace_at(size_t position) const {
    if (!has(position)) return false;
    const char character = text_[position];
    return character == ' ' || character == '\t' || character == '\n' || character == '\r';
  }

  // '@' は直後に識別子が続くときだけ識別子の先頭になる
  bool identifier_starts_at(size_t position) const {
    const char character = text_[position];
    if (!is_identifier_start(character)) return false;
    if (character != '@') return true;

    return has(position + 1) && is_identifier_character(text_[position + 1]) && text_[position + 1] != '@';
  }

  void read_identifier();
  void read_number();
  void read_string(char quote);

  std::string_view text_;
  const std::string& file_;
  const std::vector<Location>& locations_;
  size_t position_ = 0;
  Token token_;
};

}  // namespace kodama::script
