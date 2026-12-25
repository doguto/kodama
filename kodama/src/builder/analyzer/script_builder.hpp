#pragma once
#include <string>
#include <vector>

#include "builder/analyzer/tree_context.hpp"
#include "builder/component_schema.hpp"
#include "builder/parser/xml_element.hpp"
#include "script/ast/call.hpp"
#include "script/ast/expression.hpp"
#include "script/ast/statement.hpp"

namespace kodama::builder {

// 属性に書かれたスクリプトを読み、変数の使われ方を記録する
class ScriptBuilder {
 public:
  explicit ScriptBuilder(TreeContext& context) : context_(context) {}

  // <If> / <While> / <IfElse> の属性 if を、条件式 1 つとして読む
  script::ExpressionPointer build_condition(const xml::Element& element);

  // <Script> の属性 code を、文の並びとして読む
  std::vector<script::Statement> build_statements(const xml::Element& element);

  // Switch の1つの case の条件 `variable == case_value`
  script::ExpressionPointer build_case_condition(const std::string& variable, const std::string& case_value, const Location& location);

 private:
  // 変数と Condition の呼び出しを検査し、Condition の ReadonlyUse を呼び出しの引数に加えた式を返す。
  // ツリーの中身では '@' を使えない
  script::ExpressionPointer resolve(const script::ExpressionPointer& expression);

  // 引数はポートとして検査する
  script::ExpressionPointer resolve_call(const script::ExpressionPointer& expression, const script::Call& call);

  // schema が nullptr なら未登録の Condition で、ポートの型は検査しない
  void check_argument(const script::Call& call, const script::CallArgument& argument, const ComponentSchema* schema);

  TreeContext& context_;
};

}  // namespace kodama::builder
