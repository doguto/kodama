#pragma once
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/port.hpp"
#include "builder/ir/signature.hpp"
#include "builder/ir/visitor.hpp"
#include "script/ast/call.hpp"
#include "script/ast/variable.hpp"

namespace kodama::builder {

// 展開済みの木を複製し、キーを付け替える
class NodeRemapper final : private ir::Visitor {
 public:
  // resolve はキーを "{新しいキー}" かリテラルにする。
  // リテラルになったスクリプトの変数は、signature にあるそのキーの型で読む（無ければ書き方から決める）
  NodeRemapper(std::function<std::string(const std::string&)> resolve, const ir::Signature* signature, std::string name_prefix)
      : resolve_(std::move(resolve)), signature_(signature), name_prefix_(std::move(name_prefix)) {}

  std::unique_ptr<ir::Node> remap(const ir::Node& node);

 private:
  void visit(const ir::Action& node) override;
  void visit(const ir::Script& node) override;
  void visit(const ir::Constant& node) override;
  void visit(const ir::Decorator& node) override;
  void visit(const ir::Repeat& node) override;
  void visit(const ir::Retry& node) override;
  void visit(const ir::Timeout& node) override;
  void visit(const ir::Delay& node) override;
  void visit(const ir::If& node) override;
  void visit(const ir::While& node) override;
  void visit(const ir::CustomDecorator& node) override;
  void visit(const ir::Control& node) override;
  void visit(const ir::Parallel& node) override;
  void visit(const ir::ParallelAll& node) override;
  void visit(const ir::IfElse& node) override;
  void visit(const ir::Switch& node) override;
  void visit(const ir::CustomControl& node) override;

  std::string name_of(const ir::Node& node) const;
  std::vector<std::unique_ptr<ir::Node>> remap(const std::vector<std::unique_ptr<ir::Node>>& children);

  ir::Ports remap(const ir::Ports& ports) const;
  std::vector<script::Statement> remap(const std::vector<script::Statement>& statements) const;

  // リテラルは付け替えるところがないので、元の式を共有する
  script::ExpressionPointer remap(const script::ExpressionPointer& expression) const;
  script::ExpressionPointer remap_variable(const script::Variable& variable) const;
  script::ExpressionPointer remap_call(const script::Call& call) const;

  std::function<std::string(const std::string&)> resolve_;
  const ir::Signature* signature_;
  std::string name_prefix_;

  // visit が作ったノード
  std::unique_ptr<ir::Node> result_;
};

}  // namespace kodama::builder
