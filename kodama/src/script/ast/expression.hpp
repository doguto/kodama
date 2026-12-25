#pragma once
#include <memory>

#include "kodama/core/location.hpp"

namespace kodama::script {

// 式。作ったあとは書き換えないので、複製した木どうしで部分式を共有できる
class Expression {
 public:
  virtual ~Expression() = default;

  Location location;

 protected:
  explicit Expression(const Location& location) : location(location) {}
};

using ExpressionPointer = std::shared_ptr<const Expression>;

}  // namespace kodama::script
