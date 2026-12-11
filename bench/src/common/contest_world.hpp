#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "common/contest.hpp"
#include "common/world.hpp"

// 独自ロボコンの条件と代入を、World の添字に解決したもの. World を使うライブラリ（bt.cc・beehive）の葉が使う
namespace contest {

// 整数か変数の添字
struct Value {
  bool is_key = false;
  std::size_t index = 0;
  int64_t constant = 0;

  int64_t get(const World& world) const { return is_key ? world.values[index] : constant; }
};

inline Value value_of(World& world, const Operand& operand) {
  return operand.is_key ? Value{ true, world.index(operand.key), 0 } : Value{ false, 0, operand.value };
}

struct Check {
  std::size_t key;
  Op op;
  Value value;

  bool test(const World& world) const { return compare(world.values[key], op, value.get(world)); }
};

inline Check check_of(World& world, const Condition& condition) {
  return { world.index(condition.key), op_of(condition.op), value_of(world, condition.value) };
}

inline std::vector<Check> values_of(World& world, const std::vector<Condition>& conditions) {
  std::vector<Check> out;
  for (const auto& condition : conditions) out.push_back(check_of(world, condition));
  return out;
}

inline bool all_true(const World& world, const std::vector<Check>& checks) {
  for (const auto& check : checks)
    if (!check.test(world)) return false;
  return true;
}

struct Assign {
  std::size_t key;
  bool add;
  Value value;

  void apply(World& world) const {
    const int64_t right = value.get(world);
    world.values[key] = add ? world.values[key] + right : right;
  }
};

inline Assign assign_of(World& world, const Assignment& assignment) {
  return { world.index(assignment.key), assignment.op == "+=", value_of(world, assignment.value) };
}

}  // namespace contest
