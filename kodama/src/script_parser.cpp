#include "kodama/script/parser.hpp"

#include <charconv>
#include <cstdlib>

#include "kodama/core/status.hpp"

namespace kodama::script {

const char* type_name(Type t) {
  switch (t) {
    case Type::Unknown: return "unknown";
    case Type::Int: return "int";
    case Type::Double: return "double";
    case Type::Bool: return "bool";
    case Type::String: return "string";
  }
  return "?";
}

namespace {

enum class T : uint8_t { End, Ident, Int, Double, Str, True, False, Punct };

struct Tok {
  T t = T::End;
  std::string text;  // Ident / Str / Punct
  int64_t i = 0;
  double d = 0;
  size_t at = 0;
};

class Parser {
 public:
  Parser(std::string_view s, const std::string& file, const std::vector<Loc>& locs) : s_(s), file_(file), locs_(locs) {
    next();
  }

  std::shared_ptr<Code> condition() {
    auto c = std::make_shared<Code>();
    c->file = file_;
    c->condition = true;
    c->cond = expr();
    if (tok_.t != T::End) fail(tok_.at, "unexpected '" + tok_.text + "'");
    return c;
  }

  std::shared_ptr<Code> script() {
    auto c = std::make_shared<Code>();
    c->file = file_;
    while (tok_.t != T::End) {
      if (is(";")) {
        next();
        continue;
      }
      c->stmts.push_back(stmt());
      if (tok_.t != T::End && !is(";")) fail(tok_.at, "expected ';'");
    }
    if (c->stmts.empty()) fail(0, "empty script");
    return c;
  }

 private:
  Loc loc(size_t at) const {
    if (at < locs_.size()) return locs_[at];
    if (!locs_.empty()) {
      Loc l = locs_.back();
      l.col += static_cast<int>(at - locs_.size() + 1);
      return l;
    }
    return {1, static_cast<int>(at) + 1};
  }
  [[noreturn]] void fail(size_t at, const std::string& msg) const {
    Loc l = loc(at);
    throw Error(file_ + ":" + std::to_string(l.line) + ":" + std::to_string(l.col) + ": " + msg);
  }

  bool is(std::string_view p) const { return tok_.t == T::Punct && tok_.text == p; }

  static bool ident_start(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '@'; }
  static bool ident_char(char c) { return ident_start(c) || (c >= '0' && c <= '9'); }

  void next() {
    while (p_ < s_.size() && (s_[p_] == ' ' || s_[p_] == '\t' || s_[p_] == '\n' || s_[p_] == '\r')) p_++;
    tok_ = Tok{};
    tok_.at = p_;
    if (p_ >= s_.size()) return;
    char c = s_[p_];
    if (ident_start(c) && !(c == '@' && (p_ + 1 >= s_.size() || !ident_char(s_[p_ + 1]) || s_[p_ + 1] == '@'))) {
      size_t b = p_;
      while (p_ < s_.size() && ident_char(s_[p_])) p_++;
      tok_.text = std::string(s_.substr(b, p_ - b));
      tok_.t = tok_.text == "true" ? T::True : tok_.text == "false" ? T::False : T::Ident;
      return;
    }
    if ((c >= '0' && c <= '9') || (c == '.' && p_ + 1 < s_.size() && s_[p_ + 1] >= '0' && s_[p_ + 1] <= '9')) {
      size_t b = p_;
      bool real = false;
      while (p_ < s_.size() && s_[p_] >= '0' && s_[p_] <= '9') p_++;
      if (p_ < s_.size() && s_[p_] == '.') {
        real = true;
        p_++;
        while (p_ < s_.size() && s_[p_] >= '0' && s_[p_] <= '9') p_++;
      }
      if (p_ < s_.size() && (s_[p_] == 'e' || s_[p_] == 'E')) {
        real = true;
        p_++;
        if (p_ < s_.size() && (s_[p_] == '+' || s_[p_] == '-')) p_++;
        size_t e = p_;
        while (p_ < s_.size() && s_[p_] >= '0' && s_[p_] <= '9') p_++;
        if (e == p_) fail(b, "bad number");
      }
      std::string num(s_.substr(b, p_ - b));
      if (p_ < s_.size() && ident_char(s_[p_])) fail(b, "bad number");
      if (real) {
        tok_.t = T::Double;
        tok_.d = std::strtod(num.c_str(), nullptr);
      } else {
        tok_.t = T::Int;
        auto [q, ec] = std::from_chars(num.data(), num.data() + num.size(), tok_.i);
        if (ec != std::errc()) fail(b, "integer out of range");
      }
      tok_.text = num;
      return;
    }
    if (c == '\'' || c == '"') {
      size_t b = p_++;
      std::string out;
      while (p_ < s_.size() && s_[p_] != c) out += s_[p_++];
      if (p_ >= s_.size()) fail(b, "unterminated string");
      p_++;
      tok_.t = T::Str;
      tok_.text = std::move(out);
      return;
    }
    static const char* ops[] = {":=", "+=", "-=", "*=", "/=", "==", "!=", "<=", ">=", "&&", "||",
                                "=",  "+",  "-",  "*",  "/",  "%",  "<",  ">",  "!",  "?",  ":",
                                "(",  ")",  ";"};
    for (const char* o : ops) {
      std::string_view ov(o);
      if (s_.substr(p_, ov.size()) == ov) {
        tok_.t = T::Punct;
        tok_.text = std::string(ov);
        p_ += ov.size();
        return;
      }
    }
    fail(p_, std::string("unexpected character '") + c + "'");
  }

  Stmt stmt() {
    if (tok_.t != T::Ident) fail(tok_.at, "expected a variable to assign");
    Stmt st;
    st.var = tok_.text;
    st.loc = loc(tok_.at);
    next();
    if (is(":=") || is("=")) st.op = Assign::Set;
    else if (is("+=")) st.op = Assign::Add;
    else if (is("-=")) st.op = Assign::Sub;
    else if (is("*=")) st.op = Assign::Mul;
    else if (is("/=")) st.op = Assign::Div;
    else fail(tok_.at, "expected an assignment (:=, =, +=, -=, *=, /=)");
    next();
    st.value = expr();
    return st;
  }

  Expr node(Op op, size_t at, std::vector<Expr> kids) {
    Expr e;
    e.op = op;
    e.loc = loc(at);
    e.kids = std::move(kids);
    return e;
  }

  Expr expr() {
    size_t at = tok_.at;
    Expr c = binary(0);
    if (!is("?")) return c;
    next();
    Expr a = expr();
    if (!is(":")) fail(tok_.at, "expected ':'");
    next();
    Expr b = expr();
    return node(Op::Cond, at, {std::move(c), std::move(a), std::move(b)});
  }

  // 優先順位: || < && < == != < 比較 < + - < * / %
  static int prec(const Tok& t, Op& op) {
    if (t.t != T::Punct) return -1;
    const std::string& p = t.text;
    if (p == "||") { op = Op::Or; return 0; }
    if (p == "&&") { op = Op::And; return 1; }
    if (p == "==") { op = Op::Eq; return 2; }
    if (p == "!=") { op = Op::Ne; return 2; }
    if (p == "<") { op = Op::Lt; return 3; }
    if (p == "<=") { op = Op::Le; return 3; }
    if (p == ">") { op = Op::Gt; return 3; }
    if (p == ">=") { op = Op::Ge; return 3; }
    if (p == "+") { op = Op::Add; return 4; }
    if (p == "-") { op = Op::Sub; return 4; }
    if (p == "*") { op = Op::Mul; return 5; }
    if (p == "/") { op = Op::Div; return 5; }
    if (p == "%") { op = Op::Mod; return 5; }
    return -1;
  }

  Expr binary(int min) {
    Expr l = unary();
    for (;;) {
      Op op = Op::Lit;
      int p = prec(tok_, op);
      if (p < min) return l;
      size_t at = tok_.at;
      next();
      Expr r = binary(p + 1);
      l = node(op, at, {std::move(l), std::move(r)});
    }
  }

  Expr unary() {
    size_t at = tok_.at;
    if (is("-")) {
      next();
      return node(Op::Neg, at, {unary()});
    }
    if (is("!")) {
      next();
      return node(Op::Not, at, {unary()});
    }
    return primary();
  }

  Expr primary() {
    Expr e;
    e.loc = loc(tok_.at);
    switch (tok_.t) {
      case T::Int: e.lit = Type::Int; e.i = tok_.i; break;
      case T::Double: e.lit = Type::Double; e.d = tok_.d; break;
      case T::True: case T::False: e.lit = Type::Bool; e.b = tok_.t == T::True; break;
      case T::Str: e.lit = Type::String; e.s = tok_.text; break;
      case T::Ident: e.op = Op::Var; e.s = tok_.text; break;
      case T::Punct:
        if (is("(")) {
          next();
          Expr in = expr();
          if (!is(")")) fail(tok_.at, "expected ')'");
          next();
          return in;
        }
        fail(tok_.at, "unexpected '" + tok_.text + "'");
      case T::End: fail(tok_.at, "unexpected end of expression");
    }
    next();
    return e;
  }

  std::string_view s_;
  const std::string& file_;
  const std::vector<Loc>& locs_;
  size_t p_ = 0;
  Tok tok_;
};

}  // namespace

std::shared_ptr<Code> parse_condition(std::string_view text, const std::string& file, const std::vector<Loc>& locs) {
  return Parser(text, file, locs).condition();
}
std::shared_ptr<Code> parse_script(std::string_view text, const std::string& file, const std::vector<Loc>& locs) {
  return Parser(text, file, locs).script();
}

}  // namespace kodama::script
