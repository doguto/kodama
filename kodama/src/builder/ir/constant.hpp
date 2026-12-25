#pragma once
#include <string>
#include <utility>

#include "builder/ir/node.hpp"
#include "kodama/core/status.hpp"

namespace kodama::builder::ir {

// いつも status を返す、副作用のない葉。Optimizer だけが作り、定数はこの形だけで表す
class Constant final : public Node {
 public:
  Constant(std::string name, const Location& location, Status status)
      : Node(std::move(name), location), status(status) {}

  void accept(Visitor& visitor) const override;

  Status status;
};

}  // namespace kodama::builder::ir
