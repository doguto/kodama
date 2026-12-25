#pragma once
#include <cstdint>
#include <string>

namespace kodama::script {

// 型の決まった式の木。スロットの型による分岐はコンパイルで済ませ、評価中は型を調べず確保もしない
// int は int64_t、float は double で計算する
struct BooleanEvaluator {
  virtual ~BooleanEvaluator() = default;
  virtual bool evaluate() const = 0;
};

struct IntegerEvaluator {
  virtual ~IntegerEvaluator() = default;
  virtual int64_t evaluate() const = 0;
};

struct FloatEvaluator {
  virtual ~FloatEvaluator() = default;
  virtual double evaluate() const = 0;
};

struct StringEvaluator {
  virtual ~StringEvaluator() = default;
  virtual const std::string& evaluate() const = 0;
};

}  // namespace kodama::script
