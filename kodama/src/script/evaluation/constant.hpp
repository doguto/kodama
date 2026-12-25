#pragma once
#include <cstdint>
#include <string>
#include <utility>

#include "script/evaluation/evaluator.hpp"

namespace kodama::script::evaluation {

struct ConstantInteger final : IntegerEvaluator {
  int64_t value;
  explicit ConstantInteger(int64_t value) : value(value) {}
  int64_t evaluate() const override { return value; }
};

struct ConstantFloat final : FloatEvaluator {
  double value;
  explicit ConstantFloat(double value) : value(value) {}
  double evaluate() const override { return value; }
};

struct ConstantBoolean final : BooleanEvaluator {
  bool value;
  explicit ConstantBoolean(bool value) : value(value) {}
  bool evaluate() const override { return value; }
};

struct ConstantString final : StringEvaluator {
  std::string value;
  explicit ConstantString(std::string value) : value(std::move(value)) {}
  const std::string& evaluate() const override { return value; }
};

}  // namespace kodama::script::evaluation
