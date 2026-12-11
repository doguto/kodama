#pragma once
#include <BrainTree.h>

#include <cstdint>
#include <string>
#include <vector>

#include "common/contest.hpp"
#include "engines/brain_tree/nodes/interruption.hpp"

// 独自ロボコンの葉と、BrainTree にない ParallelAll. 変数は BrainTree のブラックボードで名前を引いて読み書きする
namespace brain_tree_engine::contest {

// 整数か変数
struct Value {
  bool is_key = false;
  std::string key;
  int64_t constant = 0;

  explicit Value(const ::contest::Operand& operand) : is_key(operand.is_key), key(operand.key), constant(operand.value) {}
  int64_t get(BrainTree::Blackboard& blackboard) const { return is_key ? blackboard.getInt(key) : constant; }
};

// 条件をすべて満たせば成功
struct Conditions : BrainTree::Leaf {
  struct Check {
    std::string key;
    ::contest::Op op;
    Value value;
  };

  Conditions(BrainTree::Blackboard::Ptr blackboard, const std::vector<::contest::Condition>& conditions) : Leaf(std::move(blackboard)) {
    for (const auto& condition : conditions) checks.push_back({ condition.key, ::contest::op_of(condition.op), Value(condition.value) });
  }
  std::vector<Check> checks;

  Status update() override {
    for (const auto& check : checks) {
      if (!::contest::compare(blackboard->getInt(check.key), check.op, check.value.get(*blackboard))) return Status::Failure;
    }
    return Status::Success;
  }
};

// 全部の子の成功を待つ. 成功した子は飛ばし、1つでも失敗したら失敗（BT.CPP の ParallelAll max_failures="1"）
struct ParallelAll : BrainTree::Composite {
  explicit ParallelAll(const uint64_t* tick) : interruption(tick) {}
  Interruption interruption;
  std::vector<bool> succeeded;

  void initialize() override { succeeded.assign(children.size(), false); }

  Status update() override {
    if (interruption.resumed_after_gap()) initialize();
    bool all = true;
    for (std::size_t index = 0; index < children.size(); index++) {
      if (succeeded[index]) continue;
      const Status status = children[index]->tick();
      if (status == Status::Failure) return Status::Failure;
      if (status == Status::Success) {
        succeeded[index] = true;
      } else {
        all = false;
      }
    }
    return all ? Status::Success : Status::Running;
  }
};

// ticks tick かけて終わる動作. hold が 0 でない間は進まない
struct Work : BrainTree::Leaf {
  Work(BrainTree::Blackboard::Ptr blackboard, const ::contest::Operand& ticks, std::string hold, const uint64_t* tick)
      : Leaf(std::move(blackboard)), ticks(ticks), hold(std::move(hold)), interruption(tick) {}
  Value ticks;
  std::string hold;
  Interruption interruption;
  int64_t elapsed = 0;

  void initialize() override { elapsed = 0; }

  Status update() override {
    if (interruption.resumed_after_gap()) initialize();
    if (!hold.empty() && blackboard->getInt(hold) != 0) return Status::Running;
    return ++elapsed >= ticks.get(*blackboard) ? Status::Success : Status::Running;
  }
};

// flag が正になるまで待つ. budget tick 待っても来なければ失敗
struct WaitFor : BrainTree::Leaf {
  WaitFor(BrainTree::Blackboard::Ptr blackboard, std::string flag, int64_t budget, const uint64_t* tick)
      : Leaf(std::move(blackboard)), flag(std::move(flag)), budget(budget), interruption(tick) {}
  std::string flag;
  int64_t budget;
  Interruption interruption;
  int64_t waited = 0;

  void initialize() override { waited = 0; }

  Status update() override {
    if (interruption.resumed_after_gap()) initialize();
    if (blackboard->getInt(flag) > 0) return Status::Success;
    return ++waited >= budget ? Status::Failure : Status::Running;
  }
};

// ticks tick かけて試し、1回おきに失敗する
struct Try : BrainTree::Leaf {
  Try(int64_t ticks, const uint64_t* tick) : ticks(ticks), interruption(tick) {}
  int64_t ticks;
  Interruption interruption;
  int64_t elapsed = 0;
  int64_t attempts = 0;

  void initialize() override { elapsed = 0; }

  Status update() override {
    if (interruption.resumed_after_gap()) initialize();
    if (++elapsed < ticks) return Status::Running;
    return ++attempts % 2 == 1 ? Status::Failure : Status::Success;
  }
};

// level を 1 tick に 1 ずつ上げ、target に届いたら終わる
struct ChargeTo : BrainTree::Leaf {
  ChargeTo(BrainTree::Blackboard::Ptr blackboard, std::string level, int64_t target)
      : Leaf(std::move(blackboard)), level(std::move(level)), target(target) {}
  std::string level;
  int64_t target;

  Status update() override {
    const int value = blackboard->getInt(level) + 1;
    blackboard->setInt(level, value);
    return value >= target ? Status::Success : Status::Running;
  }
};

// すぐ終わる計算. out = (a * 7 + b) % mod
struct Compute : BrainTree::Leaf {
  Compute(BrainTree::Blackboard::Ptr blackboard, const ::contest::Node& node)
      : Leaf(std::move(blackboard)), out(node.key), a(node.a), b(node.b), mod(node.number) {}
  std::string out;
  Value a, b;
  int64_t mod;

  Status update() override {
    blackboard->setInt(out, static_cast<int>((a.get(*blackboard) * 7 + b.get(*blackboard)) % mod));
    return Status::Success;
  }
};

// すぐ終わる代入（kodama・BT.CPP の Script に当たる）
struct Set : BrainTree::Leaf {
  struct Assign {
    std::string key;
    bool add;
    Value value;
  };

  Set(BrainTree::Blackboard::Ptr blackboard, const std::vector<::contest::Assignment>& assignments) : Leaf(std::move(blackboard)) {
    for (const auto& assignment : assignments) this->assignments.push_back({ assignment.key, assignment.op == "+=", Value(assignment.value) });
  }
  std::vector<Assign> assignments;

  Status update() override {
    for (const auto& assignment : assignments) {
      const int64_t right = assignment.value.get(*blackboard);
      blackboard->setInt(assignment.key, static_cast<int>(assignment.add ? blackboard->getInt(assignment.key) + right : right));
    }
    return Status::Success;
  }
};

}  // namespace brain_tree_engine::contest
