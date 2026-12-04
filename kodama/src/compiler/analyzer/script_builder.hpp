#pragma once
#include <memory>
#include <string>

#include "compiler/analyzer/tree_context.hpp"
#include "script/ast.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// 属性に書かれたスクリプトを読み、変数の使われ方を記録する
class ScriptBuilder {
 public:
  explicit ScriptBuilder(TreeContext& context) : context_(context) {}

  // <Script code> / <Condition if> / <Precondition if> の属性 key を読む
  std::shared_ptr<script::Code> code(const xml::Element& element, const char* key, bool condition);

  // Switch の1つの case の条件 `variable == case_value`
  std::shared_ptr<script::Code> case_condition(const std::string& variable, const std::string& case_value, const Location& location);

 private:
  // ツリーの中身では '@' を使えない
  void check_variables(const script::Expression& expression) const;

  // "{key}" なら変数、それ以外はリテラルの式
  script::Expression operand(const std::string& raw, const Location& location) const;

  TreeContext& context_;
};

}  // namespace kodama::analyzer
