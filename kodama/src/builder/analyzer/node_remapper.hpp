#pragma once
#include <functional>
#include <memory>
#include <string>

#include "builder/ir.hpp"

namespace kodama::builder {

// 展開済みの木を複製し、キーを付け替える
class NodeRemapper {
 public:
  // resolve はキーを "{新しいキー}" かリテラルにする。
  // リテラルになったスクリプトの変数は、signature にあるそのキーの型で読む（無ければ書き方から決める）
  NodeRemapper(std::function<std::string(const std::string&)> resolve, const ir::Signature* signature, std::string name_prefix)
      : resolve_(std::move(resolve)), signature_(signature), name_prefix_(std::move(name_prefix)) {}

  std::unique_ptr<ir::Node> remap(const ir::Node& node) const;

 private:
  void copy_base(const ir::Node& from, ir::Node& to) const;
  ir::Ports copy_ports(const ir::Ports& ports) const;
  std::unique_ptr<script::Expression> copy_condition(const script::Expression& condition) const;
  std::vector<script::Statement> copy_statements(const std::vector<script::Statement>& statements) const;
  void rename(script::Expression& expression) const;

  std::function<std::string(const std::string&)> resolve_;
  const ir::Signature* signature_;
  std::string name_prefix_;
};

}  // namespace kodama::builder
