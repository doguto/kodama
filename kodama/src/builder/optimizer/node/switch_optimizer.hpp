#pragma once
#include <memory>

#include "builder/catalog.hpp"
#include "builder/ir.hpp"

namespace kodama::builder {

// Switch。case の式を畳み、リテラルになった case を外す（case は前から順に評価され、最初に真の case の子を選ぶ）
//   偽の case は子ごと消す。真の case はその子を default にして、後ろを消す。case がなくなれば default の子
class SwitchOptimizer {
 public:
  explicit SwitchOptimizer(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<ir::Node> optimize(std::unique_ptr<ir::Control> node) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::builder
