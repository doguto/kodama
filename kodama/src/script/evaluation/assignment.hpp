#pragma once
#include <memory>
#include <utility>

#include "kodama/blackboard/slot.hpp"
#include "script/evaluation/assigner.hpp"

namespace kodama::script::evaluation {

// 値が変わったときだけ版を上げる
template <class T, class V>
void store(Slot<T>& slot, const V& value) {
  T new_value = static_cast<T>(value);
  if (slot.value != new_value) {
    slot.value = std::move(new_value);
    slot.bump();
  }
}

template <class T, class Source>
struct Set final : Assigner {
  Slot<T>* slot;
  std::unique_ptr<Source> value;
  Set(Slot<T>* slot, std::unique_ptr<Source> value) : slot(slot), value(std::move(value)) {}
  void execute() const override { store(*slot, value->evaluate()); }
};

// x += v など。int は int64_t、float は double で計算する
template <class T, class Source, class Value, class Function>
struct Update final : Assigner {
  Slot<T>* slot;
  std::unique_ptr<Source> value;
  Update(Slot<T>* slot, std::unique_ptr<Source> value) : slot(slot), value(std::move(value)) {}
  void execute() const override { store(*slot, Function{}(static_cast<Value>(slot->value), value->evaluate())); }
};

}  // namespace kodama::script::evaluation
