#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "builder/ir/single_child_node.hpp"

namespace kodama::builder::ir {

enum class DecoratorKind : uint8_t { Inverter, ForceSuccess, ForceFailure, KeepRunningUntilFailure };

const char* kind_name(DecoratorKind kind);

// パラメータの無い組み込みのデコレータ
class Decorator final : public SingleChildNode {
 public:
  Decorator(std::string name, const Location& location, DecoratorKind kind, std::unique_ptr<Node> child)
      : SingleChildNode(std::move(name), location, std::move(child)), kind(kind) {}

  void accept(Visitor& visitor) const override;

  DecoratorKind kind;
};

}  // namespace kodama::builder::ir
