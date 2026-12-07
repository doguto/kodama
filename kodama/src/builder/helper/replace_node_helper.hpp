#pragma once
#include <memory>
#include <optional>

#include "builder/ir.hpp"
#include "kodama/core/status.hpp"

namespace kodama::builder {

// origin の名前と位置で、いつも status を返す定数を作る。定数は ir::Constant の1つの形で表す
std::unique_ptr<ir::Node> replace_with_constant_node(Status status, const ir::Node& origin);

// ir::Constant なら、いつも返す Status
std::optional<Status> constant_status(const ir::Node& node);

}  // namespace kodama::builder
