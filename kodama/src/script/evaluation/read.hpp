#pragma once
#include <string>

#include "kodama/blackboard/slot.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::script::evaluation {

template <class T>
struct ReadInteger final : IntegerEvaluator {
  const Slot<T>* slot;
  explicit ReadInteger(const Slot<T>* slot) : slot(slot) {}
  int64_t evaluate() const override { return slot->value; }
};

template <class T>
struct ReadFloat final : FloatEvaluator {
  const Slot<T>* slot;
  explicit ReadFloat(const Slot<T>* slot) : slot(slot) {}
  double evaluate() const override { return slot->value; }
};

struct ReadBoolean final : BooleanEvaluator {
  const Slot<bool>* slot;
  explicit ReadBoolean(const Slot<bool>* slot) : slot(slot) {}
  bool evaluate() const override { return slot->value; }
};

struct ReadString final : StringEvaluator {
  const Slot<std::string>* slot;
  explicit ReadString(const Slot<std::string>* slot) : slot(slot) {}
  const std::string& evaluate() const override { return slot->value; }
};

}  // namespace kodama::script::evaluation
