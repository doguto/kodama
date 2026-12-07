#pragma once
#include <cstdint>
#include <string>

namespace kodama::script {

// 型の決まった式の木。スロットの型による分岐はコンパイルで済ませ、評価中は型を調べず確保もしない
// int は int64_t、float は double で計算する
struct BooleanExpression {
  virtual ~BooleanExpression() = default;
  virtual bool evaluate() const = 0;
};

struct IntegerExpression {
  virtual ~IntegerExpression() = default;
  virtual int64_t evaluate() const = 0;
};

struct FloatExpression {
  virtual ~FloatExpression() = default;
  virtual double evaluate() const = 0;
};

struct StringExpression {
  virtual ~StringExpression() = default;
  virtual const std::string& evaluate() const = 0;
};

// 値が変わったときだけスロットの版を上げる
struct Assignment {
  virtual ~Assignment() = default;
  virtual void execute() const = 0;
};

}  // namespace kodama::script
