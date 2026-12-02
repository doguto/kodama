#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/script/check.hpp"

namespace kodama::script {

// スロットの C++ 型。スクリプトから使えるのはこれだけ
enum class SlotKind : uint8_t { Bool, I32, I64, U32, Double, Float, String, None };
SlotKind slot_kind(const SlotBase& s);
Type type_of(SlotKind k);

// 型付きの命令列。変数はスロットのポインタに解決済みで、評価中は確保しない（文字列の代入を除く）。
class Program {
 public:
  // env は infer(final = true) 済み、変数のスロットは bb に作成済みであること
  static Program compile(const Code& code, const Env& env, Blackboard& bb);

  bool test();  // Condition
  void run();   // Script

  const std::vector<SlotBase*>& reads() const { return reads_; }

 private:
  union Val {
    int64_t i;
    double d;
    bool b;
    const std::string* s;
  };
  struct Ins {
    uint8_t op;
    uint8_t k = 0;  // SlotKind または比較の種類
    int32_t a = 0;  // ジャンプ先・文字列定数の番号
    union {
      SlotBase* slot;
      int64_t i;
      double d;
    };
    Ins() : slot(nullptr) {}
  };
  friend struct Compiler;

  void exec();

  std::vector<Ins> code_;
  std::vector<Val> stack_;
  std::vector<std::string> strs_;
  std::vector<SlotBase*> reads_;
};

}  // namespace kodama::script
