// 両エンジン共通: 仮想時計、モックの葉のふるまい、実行結果
#pragma once
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <kodama/core/status.hpp>

#include "model/model.hpp"
#include "scenario/scenario.hpp"

namespace kb {

struct SimClock {
  bool virt = true;
  kodama::Clock::time_point vt{};
  kodama::Clock::time_point now() const { return virt ? vt : kodama::Clock::now(); }
};

struct MockSpec {
  std::string type;
  const NodeModel* model = nullptr;
  Behavior b;
};

// 葉のふるまいの状態機械（エンジンに依存しない部分）
struct MockCore {
  const MockSpec* spec = nullptr;
  const SimClock* clock = nullptr;
  bool started = false;
  int n = 0;
  kodama::Clock::time_point start{};

  void burn() const {
    if (!spec->b.cost_us) return;
    auto until = std::chrono::steady_clock::now() + std::chrono::nanoseconds((int64_t)(*spec->b.cost_us * 1e3));
    while (std::chrono::steady_clock::now() < until) {
    }
  }
  // 0: Running, 1: 終了（status に結果）
  template <class Until>
  bool step(kodama::Status& status, Until&& until) {
    burn();
    auto now = clock->now();
    if (!started) {
      started = true;
      n = 0;
      start = now;
    }
    const Behavior& b = spec->b;
    const double el_ms = std::chrono::duration<double, std::milli>(now - start).count();
    bool done = true;
    status = b.then.value_or(kodama::Status::Success);
    switch (b.wait.value_or(Behavior::Wait::None)) {
      case Behavior::Wait::None: break;
      case Behavior::Wait::Ticks: done = n++ >= b.ticks; break;
      case Behavior::Wait::Duration: done = el_ms >= b.ms; break;
      case Behavior::Wait::Until:
        done = until();
        if (!done && b.timeout_ms && el_ms >= *b.timeout_ms) {
          done = true;
          status = kodama::Status::Failure;
        }
        break;
    }
    if (done) started = false;
    return done;
  }
  void halt() { started = false; }
};

// 1 回の tick の中で葉がこれ以上 tick されたら、tick が返ってこない（無限ループ）とみなす
inline long g_leaf_ticks_this_tick = 0;
inline constexpr long kRunawayLeafTicks = 1'000'000;
inline void count_leaf_tick(const std::string& type) {
  if (++g_leaf_ticks_this_tick > kRunawayLeafTicks)
    throw kodama::Error("runaway: one tick did not return after " + std::to_string(kRunawayLeafTicks) +
                        " leaf ticks (last: " + type + "). Probably a Repeat / Retry around nodes that never return Running");
}

// --log: 葉が終わるたびに時刻・種別・結果を出す（kodama のみ）
inline bool g_log_leaves = false;

struct RunResult {
  std::string engine;
  std::vector<float> tick_ns, jitter_ns;
  size_t nodes = 0, reached_nodes = 0;
  std::vector<std::string> reached_names;      // 到達したノードの名前・種別・SubTree
  std::vector<std::string> unreached;          // 到達しなかった葉（一部）
  std::vector<const char*> trace;              // 葉の種別名を tick された順に
  long ticks = 0;
  int success = 0, failure = 0;
  double finish_s = -1;
  std::vector<std::pair<double, std::string>> timeline;  // 実行中の SubTree が変わった時刻
  double build_ms = 0;
};

class Engine {
 public:
  virtual ~Engine() = default;
  virtual void apply(const std::string& key, const std::string& value) = 0;
  virtual kodama::Status tick() = 0;
  virtual void after_tick(double /*t*/, RunResult&) {}
  virtual void finish(RunResult&) = 0;
};

std::unique_ptr<Engine> make_kodama(const Scenario& sc, Model& model, const std::string& kodama_xml, SimClock& clock,
                                    RunResult& r);
// exact: tickExactlyOnce を使う（既定の btcpp は tickOnce）
std::unique_ptr<Engine> make_btcpp(const Scenario& sc, Model& model, const std::string& btcpp_xml, SimClock& clock,
                                   RunResult& r, bool exact);

}  // namespace kb
