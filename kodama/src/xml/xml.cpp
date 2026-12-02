#include "kodama/xml/xml.hpp"

#include "kodama/core/status.hpp"

namespace kodama::xml {

namespace {

class Parser {
 public:
  Parser(std::string_view s, const std::string& file, bool skip_text) : s_(s), file_(file), skip_text_(skip_text) {}

  Element document() {
    skip_misc();
    if (eof()) fail("empty document");
    Element root = element();
    skip_misc();
    if (!eof()) fail("unexpected content after root element");
    return root;
  }

 private:
  [[noreturn]] void fail(const std::string& msg) const {
    throw Error(file_ + ":" + std::to_string(line_) + ":" + std::to_string(col_) + ": " + msg);
  }
  // エラー位置を巻き戻す
  Parser& at(int l, int c) {
    line_ = l;
    col_ = c;
    return *this;
  }
  bool eof() const { return p_ >= s_.size(); }
  char peek() const { return eof() ? '\0' : s_[p_]; }
  bool starts(std::string_view t) const { return s_.substr(p_, t.size()) == t; }
  void adv(size_t n = 1) {
    for (size_t i = 0; i < n && !eof(); i++, p_++) {
      if (s_[p_] == '\n') {
        line_++;
        col_ = 1;
      } else {
        col_++;
      }
    }
  }
  void ws() {
    while (!eof() && (peek() == ' ' || peek() == '\t' || peek() == '\n' || peek() == '\r')) adv();
  }
  void skip_until(std::string_view end, const char* what) {
    while (!eof() && !starts(end)) adv();
    if (eof()) fail(std::string("unterminated ") + what);
    adv(end.size());
  }
  // 空白・コメント・<?...?>・<!DOCTYPE ...>
  void skip_misc() {
    for (;;) {
      ws();
      if (starts("<!--")) skip_until("-->", "comment");
      else if (starts("<?")) skip_until("?>", "processing instruction");
      else if (starts("<!")) skip_until(">", "declaration");
      else return;
    }
  }
  static bool name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
           c == '-' || c == '.' || c == ':';
  }
  std::string name() {
    size_t b = p_;
    while (!eof() && name_char(peek())) adv();
    if (b == p_) fail("expected a name");
    return std::string(s_.substr(b, p_ - b));
  }
  std::string value(std::vector<Pos>& pos) {
    char q = peek();
    if (q != '"' && q != '\'') fail("expected quoted attribute value");
    adv();
    std::string out;
    while (!eof() && peek() != q) {
      if (peek() == '<') fail("'<' in attribute value");
      pos.push_back({line_, col_});
      if (peek() == '&') {
        out += entity();
      } else {
        out += peek();
        adv();
      }
    }
    if (eof()) fail("unterminated attribute value");
    adv();
    return out;
  }
  std::string entity() {
    static const std::pair<std::string_view, char> table[] = {
        {"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}};
    for (auto [e, c] : table)
      if (starts(e)) {
        adv(e.size());
        return std::string(1, c);
      }
    fail("unknown entity");
  }

  Element element() {
    if (peek() != '<') fail("expected '<'");
    Element e;
    e.line = line_;
    e.col = col_;
    adv();
    e.name = name();
    for (;;) {
      ws();
      if (starts("/>")) {
        adv(2);
        return e;
      }
      if (peek() == '>') {
        adv();
        break;
      }
      int l = line_, c = col_;
      std::string k = name();
      ws();
      if (peek() != '=') fail("expected '=' after attribute '" + k + "'");
      adv();
      ws();
      std::vector<Pos> pos;
      std::string v = value(pos);
      if (e.attr(k)) at(l, c).fail("duplicate attribute '" + k + "'");
      e.attrs.emplace_back(std::move(k), std::move(v));
      e.value_pos.push_back(std::move(pos));
    }
    for (;;) {
      skip_misc();
      if (eof()) fail("unclosed element <" + e.name + ">");
      if (starts("</")) {
        int l = line_, c = col_;
        adv(2);
        std::string n = name();
        if (n != e.name) at(l, c).fail("mismatched closing tag </" + n + ">, expected </" + e.name + ">");
        ws();
        if (peek() != '>') fail("expected '>'");
        adv();
        return e;
      }
      if (peek() != '<') {
        if (!skip_text_) fail("unexpected text");
        while (!eof() && peek() != '<') {
          if (peek() == '&') entity();
          else adv();
        }
        continue;
      }
      e.children.push_back(element());
    }
  }

  std::string_view s_;
  const std::string& file_;
  size_t p_ = 0;
  int line_ = 1, col_ = 1;
  bool skip_text_ = false;
};

}  // namespace

Element parse(std::string_view text, const std::string& filename, bool skip_text) {
  return Parser(text, filename, skip_text).document();
}

}  // namespace kodama::xml
