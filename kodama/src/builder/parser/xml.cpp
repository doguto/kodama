#include "builder/parser/xml.hpp"

#include <memory>

#include "kodama/core/status.hpp"

namespace kodama::xml {

namespace {

class Parser {
 public:
  Parser(std::string_view text, const std::string& file, bool skip_text) : text_(text), file_(file), file_name_(std::make_shared<const std::string>(file)), skip_text_(skip_text) {}

  Element document() {
    skip_misc();
    if (at_end()) fail("empty document");

    Element root = element();

    skip_misc();
    if (!at_end()) fail("unexpected content after root element");

    return root;
  }

 private:
  Location here() const { return {line_, column_, file_name_}; }

  [[noreturn]] void fail(const std::string& message) const {
    throw Error(file_ + ":" + std::to_string(line_) + ":" + std::to_string(column_) + ": " + message);
  }

  // エラー位置を巻き戻す
  Parser& at(int line, int column) {
    line_ = line;
    column_ = column;
    return *this;
  }

  bool at_end() const { return position_ >= text_.size(); }
  char peek() const { return at_end() ? '\0' : text_[position_]; }
  bool starts(std::string_view prefix) const { return text_.substr(position_, prefix.size()) == prefix; }

  void advance(size_t count = 1) {
    for (size_t step = 0; step < count && !at_end(); step++, position_++) {
      if (text_[position_] == '\n') {
        line_++;
        column_ = 1;
      } else {
        column_++;
      }
    }
  }

  void skip_whitespace() {
    while (!at_end() && (peek() == ' ' || peek() == '\t' || peek() == '\n' || peek() == '\r')) advance();
  }

  void skip_until(std::string_view end, const char* what) {
    while (!at_end() && !starts(end)) advance();
    if (at_end()) fail(std::string("unterminated ") + what);
    advance(end.size());
  }

  // 空白・コメント・<?...?>・<!DOCTYPE ...>
  void skip_misc() {
    for (;;) {
      skip_whitespace();

      if (starts("<!--")) skip_until("-->", "comment");
      else if (starts("<?")) skip_until("?>", "processing instruction");
      else if (starts("<!")) skip_until(">", "declaration");
      else return;
    }
  }

  static bool is_name_character(char character) {
    const bool is_letter = (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
    const bool is_digit = character >= '0' && character <= '9';
    return is_letter || is_digit || character == '_' || character == '-' || character == '.' || character == ':';
  }

  std::string name() {
    size_t begin = position_;
    while (!at_end() && is_name_character(peek())) advance();
    if (begin == position_) fail("expected a name");

    return std::string(text_.substr(begin, position_ - begin));
  }

  std::string value(std::vector<Location>& positions) {
    char quote = peek();
    if (quote != '"' && quote != '\'') fail("expected quoted attribute value");
    advance();

    std::string out;
    while (!at_end() && peek() != quote) {
      if (peek() == '<') fail("'<' in attribute value");

      positions.push_back(here());
      if (peek() == '&') {
        out += entity();
      } else {
        out += peek();
        advance();
      }
    }

    if (at_end()) fail("unterminated attribute value");
    advance();

    return out;
  }

  std::string entity() {
    static const std::pair<std::string_view, char> table[] = {
        {"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}};

    for (auto [escape_sequence, character] : table) {
      if (starts(escape_sequence)) {
        advance(escape_sequence.size());
        return std::string(1, character);
      }
    }

    fail("unknown entity");
  }

  Element element() {
    if (peek() != '<') fail("expected '<'");

    Element result;
    result.location = here();
    advance();
    result.name = name();

    for (;;) {
      skip_whitespace();

      if (starts("/>")) {
        advance(2);
        return result;
      }
      if (peek() == '>') {
        advance();
        break;
      }

      int line = line_, column = column_;
      std::string key = name();

      skip_whitespace();
      if (peek() != '=') fail("expected '=' after attribute '" + key + "'");
      advance();
      skip_whitespace();

      std::vector<Location> positions;
      std::string attribute_value = value(positions);
      if (result.get_attribute_value(key)) at(line, column).fail("duplicate attribute '" + key + "'");

      result.attributes.emplace_back(std::move(key), std::move(attribute_value));
      result.value_positions.push_back(std::move(positions));
    }

    for (;;) {
      skip_misc();
      if (at_end()) fail("unclosed element <" + result.name + ">");

      if (starts("</")) {
        int line = line_, column = column_;
        advance(2);

        std::string closing_name = name();
        if (closing_name != result.name) {
          at(line, column).fail("mismatched closing tag </" + closing_name + ">, expected </" + result.name + ">");
        }

        skip_whitespace();
        if (peek() != '>') fail("expected '>'");
        advance();

        return result;
      }

      if (peek() != '<') {
        if (!skip_text_) fail("unexpected text");

        while (!at_end() && peek() != '<') {
          if (peek() == '&') entity();
          else advance();
        }
        continue;
      }

      result.children.push_back(element());
    }
  }

  std::string_view text_;
  const std::string& file_;

  // 読んだ要素の Location がみな指す
  std::shared_ptr<const std::string> file_name_;

  size_t position_ = 0;
  int line_ = 1, column_ = 1;
  bool skip_text_ = false;
};

}  // namespace

const std::string* Element::get_attribute_value(const std::string_view key) const {
  for (auto& [attribute_name, attribute_value] : attributes) {
    if (attribute_name == key) return &attribute_value;
  }

  return nullptr;
}

const std::vector<Location>* Element::positions_of(const std::string_view key) const {
  for (size_t index = 0; index < attributes.size(); index++)
    if (attributes[index].first == key) return &value_positions[index];
  return nullptr;
}

Element parse(std::string_view text, const std::string& filename, bool skip_text) {
  return Parser(text, filename, skip_text).document();
}

}  // namespace kodama::xml
