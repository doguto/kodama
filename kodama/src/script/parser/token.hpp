#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace kodama::script {

enum class TokenKind : uint8_t { End, Identifier, Integer, Float, String, True, False, Punctuation };

struct Token {
  TokenKind kind = TokenKind::End;
  std::string text;
  int64_t integer = 0;
  double number = 0;
  size_t at = 0;
};

}  // namespace kodama::script
