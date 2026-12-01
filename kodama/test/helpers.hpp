// Shared test helpers: CHECK, test leaves, and TestTree (builder + instance).
#pragma once
#include <kodama/kodama.hpp>

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace test {
using namespace kodama;

inline int g_fail = 0;
#define CHECK(c)                                                         \
  do {                                                                   \
    if (!(c)) {                                                          \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);           \
      ::test::g_fail++;                                                  \
    }                                                                    \
  } while (0)
#define CHECK_THROWS(stmt)                                               \
  do {                                                                   \
    bool threw_ = false;                                                 \
    try { stmt; } catch (const ::kodama::Error&) { threw_ = true; }      \
    if (!threw_) {                                                       \
      std::printf("FAIL %s:%d  expected Error: %s\n", __FILE__, __LINE__, #stmt); \
      ::test::g_fail++;                                                  \
    }                                                                    \
  } while (0)

inline int report() {
  std::printf(g_fail ? "%d FAILED\n" : "all tests passed\n", g_fail);
  return g_fail != 0;
}

// programmable leaf: behaviour set per test through f / h
struct Script : Leaf {
  std::function<Status()> f = [] { return Status::Success; };
  std::function<void()> h;
  int ticks = 0, halts = 0;
  Script(Binder&) {}
  Status tick(Ctx&) override { ticks++; return f(); }
  void halt() override { halts++; if (h) h(); }
};
// pure condition: x > 0
struct IsPositive : Leaf {
  In<int> x;
  int evals = 0;
  IsPositive(Binder& b) : x(b.in<int>("x")) { b.set_pure(); }
  Status tick(Ctx&) override { evals++; return *x > 0 ? Status::Success : Status::Failure; }
};

// Registry with Script ("S") and IsPositive whose instances are collected in
// creation order (= pre-order of the tree).
struct Fixture {
  Registry R;
  std::vector<Script*> S;
  std::vector<IsPositive*> C;
  Fixture() {
    R.add("S", [this](Binder& b) { auto p = std::make_unique<Script>(b); S.push_back(p.get()); return p; });
    R.add("IsPositive", [this](Binder& b) { auto p = std::make_unique<IsPositive>(b); C.push_back(p.get()); return p; });
  }
};

// Builder and instance in one object, so tests read top-down:
//   TestTree t(f.R); t.begin(...); t.leaf("S"); t.end(); t.finalize(); t.tick();
struct TestTree {
  explicit TestTree(const Registry& r, std::shared_ptr<Blackboard> bb = std::make_shared<Blackboard>())
      : reg(r), bb_(std::move(bb)) {}
  void begin(Kind k, int32_t p = 0, int32_t p2 = 0) { b.begin(k, p, p2); }
  void end() { b.end(); }
  void leaf(const std::string& type, Attrs attrs = {}) { b.leaf(type, std::move(attrs)); }
  void finalize() { tree = std::make_unique<Tree>(b.build(), reg, bb_); }
  Blackboard& blackboard() { return *bb_; }
  Tree& operator*() { return *tree; }
  Tree* operator->() { return tree.get(); }
  Status tick() { return tree->tick(); }
  void halt() { tree->halt(); }

  const Registry& reg;
  TreeBuilder b;
  std::shared_ptr<Blackboard> bb_;
  std::unique_ptr<Tree> tree;
};

}  // namespace test
