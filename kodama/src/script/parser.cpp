#include "script/parser.hpp"

#include "script/lexer.hpp"

namespace kodama::script {

namespace {

class Parser {
 public:
  Parser(const std::string_view text, const std::string& file, const std::vector<Location>& locations) : lexer_(text, file, locations) {}

  Expression parse_condition() {
    Expression result = expression();
    if (lexer_.token().kind != TokenKind::End) lexer_.fail(lexer_.token().at, "unexpected '" + lexer_.token().text + "'");
    return result;
  }

  std::vector<Statement> parse_statements() {
    std::vector<Statement> statements;

    while (lexer_.token().kind != TokenKind::End) {
      if (lexer_.is(";")) {
        lexer_.next();
        continue;
      }

      statements.push_back(statement());
      if (lexer_.token().kind != TokenKind::End && !lexer_.is(";")) lexer_.fail(lexer_.token().at, "expected ';'");
    }

    if (statements.empty()) lexer_.fail(0, "empty script");

    return statements;
  }

 private:
  Statement statement() {
    if (lexer_.token().kind != TokenKind::Identifier) lexer_.fail(lexer_.token().at, "expected a variable to assign");

    Statement statement;
    statement.variable = lexer_.token().text;
    statement.location = lexer_.location(lexer_.token().at);
    lexer_.next();

    if (lexer_.is(":=") || lexer_.is("=")) statement.operation = Assign::Set;
    else if (lexer_.is("+=")) statement.operation = Assign::Add;
    else if (lexer_.is("-=")) statement.operation = Assign::Subtract;
    else if (lexer_.is("*=")) statement.operation = Assign::Multiply;
    else if (lexer_.is("/=")) statement.operation = Assign::Divide;
    else lexer_.fail(lexer_.token().at, "expected an assignment (:=, =, +=, -=, *=, /=)");
    lexer_.next();

    statement.value = expression();
    return statement;
  }

  Expression node(Operation operation, size_t at, std::vector<Expression> children) {
    Expression expression;
    expression.operation = operation;
    expression.location = lexer_.location(at);
    expression.children = std::move(children);
    return expression;
  }

  Expression expression() {
    size_t at = lexer_.token().at;
    Expression condition = binary(0);
    if (!lexer_.is("?")) return condition;
    lexer_.next();

    Expression when_true = expression();
    if (!lexer_.is(":")) lexer_.fail(lexer_.token().at, "expected ':'");
    lexer_.next();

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
      int level = precedence(lexer_.token(), operation);
      if (level < min) return left;

      size_t at = lexer_.token().at;
      lexer_.next();

      Expression right = binary(level + 1);
      left = node(operation, at, {std::move(left), std::move(right)});
    }
  }

  Expression unary() {
    size_t at = lexer_.token().at;

    if (lexer_.is("-")) {
      lexer_.next();
      return node(Operation::Negate, at, {unary()});
    }

    if (lexer_.is("!")) {
      lexer_.next();
      return node(Operation::Not, at, {unary()});
    }

    return primary();
  }

  Expression primary() {
    Expression result;
    result.location = lexer_.location(lexer_.token().at);

    switch (lexer_.token().kind) {
      case TokenKind::Integer:
        result.literal_type = Type::Integer;
        result.integer = lexer_.token().integer;
        break;

      case TokenKind::Float:
        result.literal_type = Type::Float;
        result.number = lexer_.token().number;
        break;

      case TokenKind::True:
      case TokenKind::False:
        result.literal_type = Type::Boolean;
        result.boolean = lexer_.token().kind == TokenKind::True;
        break;

      case TokenKind::String:
        result.literal_type = Type::String;
        result.text = lexer_.token().text;
        break;

      case TokenKind::Identifier:
        result.operation = Operation::Variable;
        result.text = lexer_.token().text;
        lexer_.next();
        if (lexer_.is("(")) call(result);
        return result;

      case TokenKind::Punctuation:
        if (lexer_.is("(")) {
          lexer_.next();
          Expression inner = expression();
          if (!lexer_.is(")")) lexer_.fail(lexer_.token().at, "expected ')'");
          lexer_.next();
          return inner;
        }
        lexer_.fail(lexer_.token().at, "unexpected '" + lexer_.token().text + "'");

      case TokenKind::End:
        lexer_.fail(lexer_.token().at, "unexpected end of expression");
    }

    lexer_.next();
    return result;
  }

  // Name(port: value, ...)。値はポートの属性と同じく、キーかリテラル
  void call(Expression& result) {
    result.operation = Operation::Call;
    lexer_.next();

    while (!lexer_.is(")")) {
      if (!result.arguments.empty()) {
        if (!lexer_.is(",")) lexer_.fail(lexer_.token().at, "expected ',' or ')'");
        lexer_.next();
      }

      if (lexer_.token().kind != TokenKind::Identifier) lexer_.fail(lexer_.token().at, "expected an argument name (port: value)");
      CallArgument argument;
      argument.port = lexer_.token().text;
      argument.location = lexer_.location(lexer_.token().at);
      lexer_.next();

      if (!lexer_.is(":")) lexer_.fail(lexer_.token().at, "expected ':' after the argument name");
      lexer_.next();

      const size_t at = lexer_.token().at;
      bool negative = false;
      if (lexer_.is("-")) {
        negative = true;
        lexer_.next();
      }

      switch (lexer_.token().kind) {
        case TokenKind::Identifier:
          if (negative) lexer_.fail(at, "cannot negate a key");
          argument.is_key = true;
          argument.text = lexer_.token().text;
          break;
        case TokenKind::Integer:
        case TokenKind::Float:
          argument.text = (negative ? "-" : "") + lexer_.token().text;
          break;
        case TokenKind::String:
        case TokenKind::True:
        case TokenKind::False:
          if (negative) lexer_.fail(at, "cannot negate '" + lexer_.token().text + "'");
          argument.text = lexer_.token().text;
          break;
        default:
          lexer_.fail(lexer_.token().at, "an argument must be a key or a literal");
      }

      lexer_.next();
      result.arguments.push_back(std::move(argument));
    }

    lexer_.next();
  }

  Lexer lexer_;
};

}  // namespace

Expression parse_condition(std::string_view text, const std::string& file, const std::vector<Location>& locations) {
  return Parser(text, file, locations).parse_condition();
}

std::vector<Statement> parse_statements(std::string_view text, const std::string& file, const std::vector<Location>& locations) {
  return Parser(text, file, locations).parse_statements();
}

}  // namespace kodama::script
