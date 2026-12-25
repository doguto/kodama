#pragma once
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/node.hpp"
#include "script/ast/statement.hpp"

namespace kodama::builder::ir {

class Script final : public Node {
 public:
  Script(std::string name, const Location& location, std::vector<script::Statement> statements)
      : Node(std::move(name), location), statements(std::move(statements)) {}

  void accept(Visitor& visitor) const override;

  std::vector<script::Statement> statements;
};

}  // namespace kodama::builder::ir
