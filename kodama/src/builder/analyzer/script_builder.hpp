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

  // <If> / <While> / <IfElse> の属性 if を、条件式 1 つとして読む
  std::unique_ptr<script::Expression> build_condition(const xml::Element& element);

  // <Script> の属性 code を、文の並びとして読む。置き場所が決まってから呼び出し元が usage.scripts に登録する
  std::vector<script::Statement> build_script(const xml::Element& element);

  // Switch の1つの case の条件 `variable == case_value`
  std::unique_ptr<script::Expression> build_case_condition(const std::string& variable, const std::string& case_value, const Location& location) const;

 private:
  // ツリーの中身では '@' を使えない。Condition の呼び出しは、引数をポートとして検査する
  void check_expression(const script::Expression& expression);

  // "{key}" なら変数、それ以外はリテラルの式
  script::Expression operand(const std::string& raw, const Location& location) const;

  TreeContext& context_;
};

}  // namespace kodama::builder
