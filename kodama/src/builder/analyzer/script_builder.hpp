#pragma once
#include <memory>
#include <string>

#include "builder/analyzer/tree_context.hpp"
#include "script/ast.hpp"
#include "builder/parser/xml.hpp"

namespace kodama::builder {

// 属性に書かれたスクリプトを読み、変数の使われ方を記録する
class ScriptBuilder {
 public:
  explicit ScriptBuilder(TreeContext& context) : context_(context) {}

  // <Script code> / <If if> / <While if> / <IfElse if> の属性 key を読む
  std::shared_ptr<script::Code> build_code(const xml::Element& element, const char* key, bool condition);

  // Switch の1つの case の条件 `variable == case_value`
  std::shared_ptr<script::Code> case_condition(const std::string& variable, const std::string& case_value, const Location& location);

 private:
  // ツリーの中身では '@' を使えない。Condition の呼び出しは、引数をポートとして検査する
  void check_expression(const script::Expression& expression);

  // "{key}" なら変数、それ以外はリテラルの式
  script::Expression operand(const std::string& raw, const Location& location) const;

  TreeContext& context_;
};

}  // namespace kodama::builder
