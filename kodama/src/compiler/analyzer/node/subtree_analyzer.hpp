#pragma once
#include <memory>
#include <string>

#include "compiler/analyzer/scope.hpp"
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// <SubTree id>。単体の検査では呼び出し先のシグネチャと引数を照らし合わせ、展開では呼び出し先の中身を再帰で組み込む
class SubTreeAnalyzer {
 public:
  explicit SubTreeAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element, const Scope& scope, const std::string& path, const std::string& name);

 private:
  std::unique_ptr<ir::Node> check(const xml::Element& element, const std::string& id, const std::string& name);
  std::unique_ptr<ir::Node> expand(const xml::Element& element, const std::string& id, const Scope& scope, const std::string& path);

  void add_root_key(const std::string& key, const ir::Signature::Key& entry, Location location);

  TreeContext& context_;
};

}  // namespace kodama::analyzer
