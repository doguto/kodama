#pragma once
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/ir.hpp"

namespace kodama::analyzer {

// キーの使われ方と <Variable> から、ツリーのシグネチャを作る。型の食い違いはここで出す
class SignatureBuilder {
 public:
  explicit SignatureBuilder(const TreeContext& context) : context_(context) {}

  // strict なら型の決まらないキーをエラーにする
  ir::Signature build() const;

 private:
  const TreeContext& context_;
};

}  // namespace kodama::analyzer
