#pragma once
#include <kodama/kodama.hpp>

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace test {
using namespace kodama;

inline int failure_count = 0;

#define CHECK(condition)                                                              \
  do {                                                                                \
    if (!(condition)) {                                                               \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition);                \
      ::test::failure_count++;                                                        \
    }                                                                                 \
  } while (0)

#define CHECK_THROWS(statement)                                                       \
  do {                                                                                \
    bool threw_ = false;                                                              \
    try {                                                                             \
      statement;                                                                      \
    } catch (const ::kodama::Error&) {                                                \
      threw_ = true;                                                                  \
    }                                                                                 \
    if (!threw_) {                                                                    \
      std::printf("FAIL %s:%d  expected Error: %s\n", __FILE__, __LINE__, #statement);\
      ::test::failure_count++;                                                        \
    }                                                                                 \
  } while (0)

inline int report() {
  std::printf(failure_count ? "%d FAILED\n" : "all tests passed\n", failure_count);
  return failure_count != 0;
}

// 振る舞いをテストごとに behavior / on_halt で設定するリーフ
struct Script : Leaf {
  std::function<Status()> behavior = [] { return Status::Success; };
  std::function<void()> on_halt;

  int starts = 0, ticks = 0, halts = 0;

  // start が tick より先に呼ばれたことを確かめる
  int ticks_at_start = -1;

  Script(Binder&) {}

  void start(Context&) override {
    starts++;
    ticks_at_start = ticks;
  }

  Status tick(Context&) override {
    ticks++;
    return behavior();
  }

  void halt() override {
    halts++;
    if (on_halt) on_halt();
  }
};

// pure な条件: x > 0
struct IsPositive : Leaf {
  In<int> value;
  int evaluations = 0;

  IsPositive(Binder& binder) : value(binder.in<int>("x")) { binder.set_pure(); }

  Status tick(Context&) override {
    evaluations++;
    return *value > 0 ? Status::Success : Status::Failure;
  }
};

// インスタンスは生成順（= ツリーの前順）に集める
struct Fixture {
  Registry registry;
  std::vector<Script*> scripts;
  std::vector<IsPositive*> conditions;

  Fixture() {
    registry.add("S", [this](Binder& binder) {
      auto created = std::make_unique<Script>(binder);
      scripts.push_back(created.get());
      return created;
    });

    registry.add("IsPositive", [this](Binder& binder) {
      auto created = std::make_unique<IsPositive>(binder);
      conditions.push_back(created.get());
      return created;
    });
  }
};

// ビルダーとインスタンスをまとめ、テストを上から順に読めるようにする
struct TestTree {
  explicit TestTree(const Registry& registry, std::shared_ptr<Blackboard> blackboard = std::make_shared<Blackboard>())
      : registry_(registry), blackboard_(std::move(blackboard)) {}

  void begin(Kind kind, int32_t parameter = 0, int32_t second_parameter = 0) { builder_.begin(kind, parameter, second_parameter); }
  void end() { builder_.end(); }
  void leaf(const std::string& type, Attributes attributes = {}) { builder_.leaf(type, std::move(attributes)); }
  void finalize() { tree = std::make_unique<Tree>(builder_.build(), registry_, blackboard_); }

  Blackboard& blackboard() { return *blackboard_; }
  Tree& operator*() { return *tree; }
  Tree* operator->() { return tree.get(); }

  Status tick() { return tree->tick(); }
  void halt() { tree->halt(); }

  const Registry& registry_;
  TreeBuilder builder_;
  std::shared_ptr<Blackboard> blackboard_;
  std::unique_ptr<Tree> tree;
};

}  // namespace test
