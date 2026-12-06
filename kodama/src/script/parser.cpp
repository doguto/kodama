#include "script/parser.hpp"

#include <charconv>
#include <cstdlib>

#include "kodama/core/status.hpp"

namespace kodama::script {

const char* type_name(Type type) {
  switch (type) {
    case Type::Unknown: return "unknown";
    case Type::Integer: return "int";
    case Type::Float: return "float";
    case Type::Boolean: return "bool";
    case Type::String: return "string";
  }
  return "?";
}

namespace {

enum class TokenKind : uint8_t { End, Identifier, Integer, Float, String, True, False, Punctuation };

struct Token {
  TokenKind kind = TokenKind::End;
  std::string text;
  int64_t integer = 0;
  double number = 0;
  size_t at = 0;
};

class Parser {
 public:
  Parser(std::string_view text, const std::string& file, const std::vector<Location>& locations)
      : text_(text), file_(file), locations_(locations) {
    next();
  }

  std::shared_ptr<Code> condition() {
    auto code = std::make_shared<Code>();
    code->file = file_;
    code->is_condition = true;
    code->condition = expression();

    if (token_.kind != TokenKind::End) fail(token_.at, "unexpected '" + token_.text + "'");

    return code;
  }

  std::shared_ptr<Code> script() {
    auto code = std::make_shared<Code>();
    code->file = file_;

    while (token_.kind != TokenKind::End) {
      if (is(";")) {
        next();
        continue;
      }

      code->statements.push_back(statement());
      if (token_.kind != TokenKind::End && !is(";")) fail(token_.at, "expected ';'");
    }

    if (code->statements.empty()) fail(0, "empty script");

    return code;
  }

 private:
  Location location(size_t at) const {
    if (at < locations_.size()) return locations_[at];

    if (!locations_.empty()) {
      Location result = locations_.back();
      result.column += static_cast<int>(at - locations_.size() + 1);
      return result;
    }

    return {1, static_cast<int>(at) + 1, nullptr};
  }

  [[noreturn]] void fail(size_t at, const std::string& message) const {
    Location where = location(at);
    throw Error(file_ + ":" + std::to_string(where.line) + ":" + std::to_string(where.column) + ": " + message);
  }

  bool is(std::string_view text) const { return token_.kind == TokenKind::Punctuation && token_.text == text; }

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

  void next() {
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

  void read_identifier() {
    size_t begin = position_;
    while (has(position_) && is_identifier_character(text_[position_])) position_++;

    token_.text = std::string(text_.substr(begin, position_ - begin));

    if (token_.text == "true") token_.kind = TokenKind::True;
    else if (token_.text == "false") token_.kind = TokenKind::False;
    else token_.kind = TokenKind::Identifier;
  }

  void read_number() {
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

  void read_string(char quote) {
    size_t begin = position_++;

    std::string out;
    while (has(position_) && text_[position_] != quote) out += text_[position_++];
    if (!has(position_)) fail(begin, "unterminated string");
    position_++;

    token_.kind = TokenKind::String;
    token_.text = std::move(out);
  }

  Statement statement() {
    if (token_.kind != TokenKind::Identifier) fail(token_.at, "expected a variable to assign");

    Statement statement;
    statement.variable = token_.text;
    statement.location = location(token_.at);
    next();

    if (is(":=") || is("=")) statement.operation = Assign::Set;
    else if (is("+=")) statement.operation = Assign::Add;
    else if (is("-=")) statement.operation = Assign::Subtract;
    else if (is("*=")) statement.operation = Assign::Multiply;
    else if (is("/=")) statement.operation = Assign::Divide;
    else fail(token_.at, "expected an assignment (:=, =, +=, -=, *=, /=)");
    next();

    statement.value = expression();
    return statement;
  }

  Expression node(Operation operation, size_t at, std::vector<Expression> children) {
    Expression expression;
    expression.operation = operation;
    expression.location = location(at);
    expression.children = std::move(children);
    return expression;
  }

  Expression expression() {
    size_t at = token_.at;
    Expression condition = binary(0);
    if (!is("?")) return condition;
    next();

    Expression when_true = expression();
    if (!is(":")) fail(token_.at, "expected ':'");
    next();

    Expression when_false = expression();
    return node(Operation::Conditional, at, {std::move(condition), std::move(when_true), std::move(when_false)});
  }

  // 優先順位: || < && < == != < 比較 < + - < * / %
  static int precedence(const Token& token, Operation& operation) {
    if (token.kind != TokenKind::Punctuation) return -1;

    static const struct {
      std::string_view text;
      Operation operation;
      int level;
    } table[] = {
        {"||", Operation::Or, 0},
        {"&&", Operation::And, 1},
        {"==", Operation::Equal, 2},
        {"!=", Operation::NotEqual, 2},
        {"<", Operation::Less, 3},
        {"<=", Operation::LessEqual, 3},
        {">", Operation::Greater, 3},
        {">=", Operation::GreaterEqual, 3},
        {"+", Operation::Add, 4},
        {"-", Operation::Subtract, 4},
        {"*", Operation::Multiply, 5},
        {"/", Operation::Divide, 5},
        {"%", Operation::Modulo, 5},
    };

    for (auto& entry : table) {
      if (token.text == entry.text) {
        operation = entry.operation;
        return entry.level;
      }
    }

    return -1;
  }

  Expression binary(int min) {
    Expression left = unary();

    for (;;) {
      Operation operation = Operation::Literal;
      int level = precedence(token_, operation);
      if (level < min) return left;

      size_t at = token_.at;
      next();

      Expression right = binary(level + 1);
      left = node(operation, at, {std::move(left), std::move(right)});
    }
  }

  Expression unary() {
    size_t at = token_.at;

    if (is("-")) {
      next();
      return node(Operation::Negate, at, {unary()});
    }

    if (is("!")) {
      next();
      return node(Operation::Not, at, {unary()});
    }

    return primary();
  }

  Expression primary() {
    Expression result;
    result.location = location(token_.at);

    switch (token_.kind) {
      case TokenKind::Integer:
        result.literal_type = Type::Integer;
        result.integer = token_.integer;
        break;

      case TokenKind::Float:
        result.literal_type = Type::Float;
        result.number = token_.number;
        break;

      case TokenKind::True:
      case TokenKind::False:
        result.literal_type = Type::Boolean;
        result.boolean = token_.kind == TokenKind::True;
        break;

      case TokenKind::String:
        result.literal_type = Type::String;
        result.text = token_.text;
        break;

      case TokenKind::Identifier:
        result.operation = Operation::Variable;
        result.text = token_.text;
        next();
        if (is("(")) call(result);
        return result;

      case TokenKind::Punctuation:
        if (is("(")) {
          next();
          Expression inner = expression();
          if (!is(")")) fail(token_.at, "expected ')'");
          next();
          return inner;
        }
        fail(token_.at, "unexpected '" + token_.text + "'");

      case TokenKind::End:
        fail(token_.at, "unexpected end of expression");
    }

    next();
    return result;
  }

  // Name(port: value, ...)。値はポートの属性と同じく、キーかリテラル
  void call(Expression& result) {
    result.operation = Operation::Call;
    next();

    while (!is(")")) {
      if (!result.arguments.empty()) {
        if (!is(",")) fail(token_.at, "expected ',' or ')'");
        next();
      }

      if (token_.kind != TokenKind::Identifier) fail(token_.at, "expected an argument name (port: value)");
      CallArgument argument;
      argument.port = token_.text;
      argument.location = location(token_.at);
      next();

      if (!is(":")) fail(token_.at, "expected ':' after the argument name");
      next();

      const size_t at = token_.at;
      bool negative = false;
      if (is("-")) {
        negative = true;
        next();
      }

      switch (token_.kind) {
        case TokenKind::Identifier:
          if (negative) fail(at, "cannot negate a key");
          argument.is_key = true;
          argument.text = token_.text;
          break;
        case TokenKind::Integer:
        case TokenKind::Float:
          argument.text = (negative ? "-" : "") + token_.text;
          break;
        case TokenKind::String:
        case TokenKind::True:
        case TokenKind::False:
          if (negative) fail(at, "cannot negate '" + token_.text + "'");
          argument.text = token_.text;
          break;
        default:
          fail(token_.at, "an argument must be a key or a literal");
      }

      next();
      result.arguments.push_back(std::move(argument));
    }

    next();
  }

  std::string_view text_;
  const std::string& file_;
  const std::vector<Location>& locations_;
  size_t position_ = 0;
  Token token_;
};

}  // namespace

std::shared_ptr<Code> parse_condition(std::string_view text, const std::string& file, const std::vector<Location>& locations) {
  return Parser(text, file, locations).condition();
}

std::shared_ptr<Code> parse_script(std::string_view text, const std::string& file, const std::vector<Location>& locations) {
  return Parser(text, file, locations).script();
}

}  // namespace kodama::script
