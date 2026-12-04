#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "script/check.hpp"

namespace kodama::script {

// スクリプトから使えるスロットの C++ 型はこれだけ
enum class SlotKind : uint8_t { Boolean, Integer32, Integer64, UnsignedInteger32, Double, Float, String, None };

SlotKind slot_kind(const SlotBase& slot);
SlotKind slot_kind(const SlotType& slot_type);
Type type_of(SlotKind kind);

// 型付きの命令列。変数はスロットのポインタに解決済みで、評価中は確保しない（文字列の代入を除く）。
class Program {
 public:
  // environment は infer(final = true) 済み、変数のスロットは blackboard に作成済みであること
  static Program compile(const Code& code, const Environment& environment, Blackboard& blackboard);

  // Condition
  bool test();

  // Script
  void run();

  const std::vector<SlotBase*>& reads() const { return reads_; }

 private:
  union Value {
    int64_t integer;
    double number;
    bool boolean;
    const std::string* text;
  };

  struct Instruction {
    uint8_t operation;

    // SlotKind または比較の種類
    uint8_t kind = 0;

    // ジャンプ先・文字列定数の番号
    int32_t operand = 0;

    union {
      SlotBase* slot;
      int64_t integer;
      double number;
    };

    Instruction() : slot(nullptr) {}
  };

  friend struct Compiler;

  void execute();

  std::vector<Instruction> code_;
  std::vector<Value> stack_;
  std::vector<std::string> strings_;
  std::vector<SlotBase*> reads_;
};

}  // namespace kodama::script
