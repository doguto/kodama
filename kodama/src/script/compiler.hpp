#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "script/check.hpp"

namespace kodama::script {

// 型の決まった式の木。スロットの型による分岐はコンパイルで済ませ、評価中は型を調べず確保もしない
// （文字列の代入を除く）。命令列を解釈するより 2〜5 倍速かった。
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

// Operation::Call を、登録した Condition を呼ぶ式にする（Generator が渡す）
using CallCompiler = std::function<std::unique_ptr<BooleanExpression>(const Expression& call)>;

// environment は infer(final = true) 済み、変数のスロットは blackboard に作成済みであること
std::unique_ptr<BooleanExpression> compile_condition(const Expression& condition, const Environment& environment, Blackboard& blackboard,
                                                     const CallCompiler& call);
std::vector<std::unique_ptr<Assignment>> compile_script(const std::vector<Statement>& statements, const Environment& environment,
                                                        Blackboard& blackboard, const CallCompiler& call);

}  // namespace kodama::script
