#pragma once
#include <kodama/kodama.hpp>
#include <kodama/detail/tree/kind.hpp>

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace test {
using namespace kodama;
using namespace kodama::builder;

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

inline std::string error_of(const std::function<void()>& function) {
  try {
    function();
  } catch (const Error& error) {
    return error.what();
  }
  return "";
}

inline bool has(const std::string& text, const std::string& part) {
  if (text.find(part) != std::string::npos) return true;

  std::printf("  got: %s\n", text.c_str());
  return false;
}

// 属性の一覧: {名前, 値}
using Attributes = std::vector<std::pair<std::string, std::string>>;

struct Script;
struct IsPositive;

// 生成された葉を、生成順（= ツリーの前順）に集める先
struct Collector {
  std::vector<Script*> scripts;
  std::vector<IsPositive*> conditions;

  // 登録時に作って捨てる葉は集めないよう、ツリーを作る間だけ設定する
  inline static Collector* current = nullptr;
};

// 振る舞いをテストごとに behavior / halt_behavior で設定する Action
struct Script : Action {
  std::function<Status()> behavior = [] { return Status::Success; };
  std::function<void()> halt_behavior;

  int starts = 0, ticks = 0, halts = 0;

  // start が tick より先に呼ばれたことを確かめる
  int ticks_at_start = -1;

  Script() {
    if (Collector::current) Collector::current->scripts.push_back(this);
  }

  void on_start(Context&) override {
    starts++;
    ticks_at_start = ticks;
  }

  Status on_tick(Context&) override {
    ticks++;
    return behavior();
  }

  void on_halt() override {
    halts++;
    if (halt_behavior) halt_behavior();
  }
};

// 条件: x > 0。式の中で IsPositive(x: key) と呼ぶ
struct IsPositive : Condition {
  In<int> value{this, "x"};
  int evaluations = 0;

  IsPositive() {
    if (Collector::current) Collector::current->conditions.push_back(this);
  }

  bool evaluate(Context&) override {
    evaluations++;
    return *value > 0;
  }
};

struct Fixture : Collector {
  // 実行系や平坦化をそのまま確かめるテストは false にし、定義ファイルどおりの木で動かす
  inline static bool optimization = true;

  TreeBuilder builder;

  Fixture() {
    builder.set_optimization(optimization);
    builder.register_node<Script>("S");
    builder.register_condition<IsPositive>("IsPositive");
  }

  // <Kodama><Tree> で包んで作る
  std::unique_ptr<Tree> build(
      const std::string& body, std::shared_ptr<Blackboard> blackboard = nullptr, const std::string& variables = "") {
    return build_file("<Kodama><Tree id='T'>" + variables + body + "</Tree></Kodama>", "T", std::move(blackboard));
  }

  std::unique_ptr<Tree> build_file(const std::string& xml, std::string_view id, std::shared_ptr<Blackboard> blackboard = nullptr) {
    Collector* previous = Collector::current;
    Collector::current = this;
    try {
      auto tree = builder.build(xml, id, std::move(blackboard), "t.xml");
      Collector::current = previous;
      return tree;
    } catch (...) {
      Collector::current = previous;
      throw;
    }
  }
};

inline std::string escape(const std::string& text) {
  std::string out;
  for (char character : text) {
    if (character == '&') out += "&amp;";
    else if (character == '<') out += "&lt;";
    else if (character == '>') out += "&gt;";
    else if (character == '"') out += "&quot;";
    else out += character;
  }
  return out;
}

// begin / leaf / end で XML を組み立て、テストを上から順に読めるようにする
struct TestTree {
  explicit TestTree(Fixture& fixture, std::shared_ptr<Blackboard> blackboard = std::make_shared<Blackboard>())
      : fixture_(fixture), blackboard_(std::move(blackboard)) {}

  void begin(Kind kind, int32_t parameter = 0, int32_t second_parameter = 0) {
    std::string tag = kind_name(kind);
    std::string attributes;

    auto add = [&](const char* name, int32_t value) { attributes += std::string(" ") + name + "='" + std::to_string(value) + "'"; };

    switch (kind) {
      case Kind::Parallel:
        add("success_count", parameter);
        add("failure_count", second_parameter);
        break;
      case Kind::ParallelAll: add("max_failures", parameter); break;
      case Kind::Repeat: add("cycles", parameter); break;
      case Kind::Retry: add("attempts", parameter); break;
      case Kind::Timeout:
      case Kind::Delay: add("milliseconds", parameter); break;
      default: break;
    }

    xml_ += "<" + tag + attributes + ">";
    open_.push_back(tag);
  }

  // If・While など、属性を文字列で書く要素
  void begin(const std::string& tag, Attributes attributes) {
    xml_ += "<" + tag;
    for (auto& [name, value] : attributes) xml_ += " " + name + "=\"" + escape(value) + "\"";
    xml_ += ">";
    open_.push_back(tag);
  }

  void end() {
    xml_ += "</" + open_.back() + ">";
    open_.pop_back();
  }

  void leaf(const std::string& type, Attributes attributes = {}) {
    xml_ += "<" + type;
    for (auto& [name, value] : attributes) xml_ += " " + name + "=\"" + escape(value) + "\"";
    xml_ += "/>";
  }

  void finalize() {
    try {
      tree = fixture_.build(xml_, blackboard_);
    } catch (const Error& error) {
      std::fprintf(stderr, "build failed: %s\n  %s\n", error.what(), xml_.c_str());
      throw;
    }
  }

  Blackboard& blackboard() { return *blackboard_; }
  Tree& operator*() { return *tree; }
  Tree* operator->() { return tree.get(); }

  Status tick() { return tree->tick(); }
  void halt() { tree->halt(); }

  Fixture& fixture_;
  std::shared_ptr<Blackboard> blackboard_;
  std::string xml_;
  std::vector<std::string> open_;
  std::unique_ptr<Tree> tree;
};

}  // namespace test
