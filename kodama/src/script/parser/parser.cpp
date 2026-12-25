#include "script/parser/parser.hpp"

#include "script/ast/binary.hpp"
#include "script/ast/boolean_literal.hpp"
#include "script/ast/call.hpp"
#include "script/ast/conditional.hpp"
#include "script/ast/float_literal.hpp"
#include "script/ast/integer_literal.hpp"
#include "script/ast/string_literal.hpp"
#include "script/ast/unary.hpp"
#include "script/ast/variable.hpp"
#include "script/parser/lexer.hpp"

namespace kodama::script {

namespace {

class Parser {
 public:
  Parser(const std::string_view text, const std::string& file, const std::vector<Location>& locations) : lexer_(text, file, locations) {}

  ExpressionPointer parse_condition() {
    ExpressionPointer result = expression();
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

    if (lexer_.is(":=") || lexer_.is("=")) statement.assignment_operator = AssignmentOperator::Set;
    else if (lexer_.is("+=")) statement.assignment_operator = AssignmentOperator::Add;
    else if (lexer_.is("-=")) statement.assignment_operator = AssignmentOperator::Subtract;
    else if (lexer_.is("*=")) statement.assignment_operator = AssignmentOperator::Multiply;
    else if (lexer_.is("/=")) statement.assignment_operator = AssignmentOperator::Divide;
    else lexer_.fail(lexer_.token().at, "expected an assignment (:=, =, +=, -=, *=, /=)");
    lexer_.next();

    statement.value = expression();
    return statement;
  }

  ExpressionPointer expression() {
    const Location location = lexer_.location(lexer_.token().at);
    ExpressionPointer condition = binary(0);
    if (!lexer_.is("?")) return condition;
    lexer_.next();

    ExpressionPointer when_true = expression();
    if (!lexer_.is(":")) lexer_.fail(lexer_.token().at, "expected ':'");
    lexer_.next();

    ExpressionPointer when_false = expression();
    return std::make_shared<Conditional>(location, std::move(condition), std::move(when_true), std::move(when_false));
  }

  // 優先順位: || < && < == != < 比較 < + - < * / %
  static int precedence(const Token& token, BinaryOperator& binary_operator) {
    if (token.kind != TokenKind::Punctuation) return -1;

    static const struct {
      std::string_view text;
      BinaryOperator binary_operator;
      int level;
    } table[] = {
        {"||", BinaryOperator::Or, 0},
        {"&&", BinaryOperator::And, 1},
        {"==", BinaryOperator::Equal, 2},
        {"!=", BinaryOperator::NotEqual, 2},
        {"<", BinaryOperator::Less, 3},
        {"<=", BinaryOperator::LessEqual, 3},
        {">", BinaryOperator::Greater, 3},
        {">=", BinaryOperator::GreaterEqual, 3},
        {"+", BinaryOperator::Add, 4},
        {"-", BinaryOperator::Subtract, 4},
        {"*", BinaryOperator::Multiply, 5},
        {"/", BinaryOperator::Divide, 5},
        {"%", BinaryOperator::Modulo, 5},
    };

    for (auto& entry : table) {
      if (token.text == entry.text) {
        binary_operator = entry.binary_operator;
        return entry.level;
      }
    }

    return -1;
  }

  ExpressionPointer binary(int min) {
    ExpressionPointer left = unary();

    for (;;) {
      BinaryOperator binary_operator{};
      int level = precedence(lexer_.token(), binary_operator);
      if (level < min) return left;

      const Location location = lexer_.location(lexer_.token().at);
      lexer_.next();

      ExpressionPointer right = binary(level + 1);
      left = std::make_shared<Binary>(location, binary_operator, std::move(left), std::move(right));
    }
  }

  ExpressionPointer unary() {
    const Location location = lexer_.location(lexer_.token().at);

    if (lexer_.is("-")) {
      lexer_.next();
      return std::make_shared<Unary>(location, UnaryOperator::Negate, unary());
    }

    if (lexer_.is("!")) {
      lexer_.next();
      return std::make_shared<Unary>(location, UnaryOperator::Not, unary());
    }

    return primary();
  }

  ExpressionPointer primary() {
    const Token token = lexer_.token();
    const Location location = lexer_.location(token.at);

    if (token.kind == TokenKind::End) lexer_.fail(token.at, "unexpected end of expression");
    if (token.kind == TokenKind::Punctuation && token.text != "(") lexer_.fail(token.at, "unexpected '" + token.text + "'");

    lexer_.next();

    switch (token.kind) {
      case TokenKind::Integer: return std::make_shared<IntegerLiteral>(location, token.integer);
      case TokenKind::Float: return std::make_shared<FloatLiteral>(location, token.number);
      case TokenKind::True: return std::make_shared<BooleanLiteral>(location, true);
      case TokenKind::False: return std::make_shared<BooleanLiteral>(location, false);
      case TokenKind::String: return std::make_shared<StringLiteral>(location, token.text);
      case TokenKind::Identifier:
        if (lexer_.is("(")) return std::make_shared<Call>(location, token.text, call_arguments());
        return std::make_shared<Variable>(location, token.text);
      default: break;
    }

    ExpressionPointer inner = expression();
    if (!lexer_.is(")")) lexer_.fail(lexer_.token().at, "expected ')'");
    lexer_.next();
    return inner;
  }

  // Name(port: value, ...) の括弧の中。値はポートの属性と同じく、キーかリテラル
  std::vector<CallArgument> call_arguments() {
    std::vector<CallArgument> arguments;
    lexer_.next();

    while (!lexer_.is(")")) {
      if (!arguments.empty()) {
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
      arguments.push_back(std::move(argument));
    }

    lexer_.next();
    return arguments;
  }

  Lexer lexer_;
};

}  // namespace

ExpressionPointer parse_condition(std::string_view text, const std::string& file, const std::vector<Location>& locations) {
  return Parser(text, file, locations).parse_condition();
}

std::vector<Statement> parse_statements(std::string_view text, const std::string& file, const std::vector<Location>& locations) {
  return Parser(text, file, locations).parse_statements();
}

}  // namespace kodama::script
