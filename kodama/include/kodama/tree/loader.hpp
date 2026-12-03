#pragma once
#include <cstdint>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "kodama/script/ast.hpp"
#include "kodama/tree/builder.hpp"
#include "kodama/tree/definition.hpp"
#include "kodama/xml/xml.hpp"

namespace kodama {

// SubTree の呼び出しごとのキー解決
struct Scope {
  const Scope* parent = nullptr;

  // 呼び出しごとに非公開キーを分けるための接頭辞（根は空）
  std::string prefix;

  // 内側のキー -> 解決済みの値
  std::vector<std::pair<std::string, std::string>> arguments;

  bool autoremap = false;

  std::string resolve(const std::string& key) const;

  // "{key}" ならキーを解決、それ以外はリテラルのまま
  std::string value(const std::string& raw) const;
};

// <Kodama> 要素の中の <Tree> を、SubTree を展開しながら TreeDefinition に組み立てる
class Loader {
 public:
  Loader(const xml::Element& root, const std::string& file) : root_(root), file_(file) {}

  [[noreturn]] void fail(const xml::Element& element, const std::string& message) const;

  const xml::Element& tree(std::string_view id, const xml::Element& at) const;
  std::shared_ptr<const TreeDefinition> build(const xml::Element& tree);
  void add_variable(const xml::Element& element);
  size_t tree_count() const;

 private:
  std::vector<script::Location> locations(const xml::Element& element, std::string_view key) const;

  // SubTree の引数に合わせて変数名を付け替える。リテラルが渡された変数は定数になる
  void remap(script::Expression& expression, const Scope& scope) const;

  std::shared_ptr<const script::Code> code(const xml::Element& element, const char* key, bool condition, const Scope& scope) const;

  // "{key}" なら変数、それ以外はリテラルの式
  script::Expression operand(const std::string& raw, const Scope& scope, script::Location location) const;

  // SwitchN も受け付ける
  void switch_node(
      TreeBuilder& builder,
      const xml::Element& element,
      const Scope& scope,
      const std::string& path,
      const std::string& name);

  void only(const xml::Element& element, std::initializer_list<std::string_view> keys) const;
  int32_t integer(const xml::Element& element, const std::string& key, const std::string& text) const;

  void expand(TreeBuilder& builder, const xml::Element& tree, const Scope& scope, const std::string& path);
  void node(TreeBuilder& builder, const xml::Element& element, const Scope& scope, const std::string& path);

  const xml::Element& root_;
  const std::string& file_;

  // 再帰 SubTree の検出用
  std::vector<std::string> stack_;

  // Tree の id ごとの呼び出し回数。非公開キーの接頭辞に使う
  std::map<std::string, int> calls_;

  std::vector<VariableDeclaration> variables_;
};

}  // namespace kodama
