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

namespace kodama_bench {

struct SimulatedClock {
  bool is_virtual = true;
  kodama::Clock::time_point virtual_time{};
  kodama::Clock::time_point now() const { return is_virtual ? virtual_time : kodama::Clock::now(); }
};

struct MockSpecification {
  std::string type;
  const NodeModel* model = nullptr;
  Behavior behavior;
};

// 葉のふるまいの状態機械（エンジンに依存しない部分）
struct MockCore {
  const MockSpecification* specification = nullptr;
  const SimulatedClock* clock = nullptr;
  bool started = false;
  int tick_count = 0;
  kodama::Clock::time_point start{};

  void burn() const {
    if (!specification->behavior.cost_microseconds) return;
    auto until = std::chrono::steady_clock::now() + std::chrono::nanoseconds((int64_t)(*specification->behavior.cost_microseconds * 1e3));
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
      tick_count = 0;
      start = now;
    }
    const Behavior& behavior = specification->behavior;
    const double elapsed_milliseconds = std::chrono::duration<double, std::milli>(now - start).count();
    bool done = true;
    status = behavior.then.value_or(kodama::Status::Success);
    switch (behavior.wait.value_or(Behavior::Wait::None)) {
      case Behavior::Wait::None: break;
      case Behavior::Wait::Ticks: done = tick_count++ >= behavior.ticks; break;
      case Behavior::Wait::Duration: done = elapsed_milliseconds >= behavior.milliseconds; break;
      case Behavior::Wait::Until:
        done = until();
        if (!done && behavior.timeout_milliseconds && elapsed_milliseconds >= *behavior.timeout_milliseconds) {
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
inline long leaf_ticks_this_tick = 0;
inline constexpr long kRunawayLeafTicks = 1'000'000;
inline void count_leaf_tick(const std::string& type) {
  if (++leaf_ticks_this_tick > kRunawayLeafTicks)
    throw kodama::Error("runaway: one tick did not return after " + std::to_string(kRunawayLeafTicks) +
                        " leaf ticks (last: " + type + "). Probably a Repeat / Retry around nodes that never return Running");
}

// --log: 葉が終わるたびに時刻・種別・結果を出す（kodama のみ）
inline bool log_leaves = false;

struct RunResult {
  std::string engine;
  std::vector<float> tick_nanoseconds, jitter_nanoseconds;
  size_t nodes = 0, reached_nodes = 0;
  std::vector<std::string> reached_names;      // 到達したノードの名前・種別・SubTree
  std::vector<std::string> unreached;          // 到達しなかった葉（一部）
  std::vector<const char*> trace;              // 葉の種別名を tick された順に
  long ticks = 0;
  int success = 0, failure = 0;
  double finish_seconds = -1;
  std::vector<std::pair<double, std::string>> timeline;  // 実行中の SubTree が変わった時刻
  double build_milliseconds = 0;
};

class Engine {
 public:
  virtual ~Engine() = default;
  virtual void apply(const std::string& key, const std::string& value) = 0;
  virtual kodama::Status tick() = 0;
  virtual void after_tick(double /*t*/, RunResult&) {}
  virtual void finish(RunResult&) = 0;
};

std::unique_ptr<Engine> make_kodama(const Scenario& scenario, Model& model, const std::string& kodama_xml, SimulatedClock& clock,
                                    RunResult& result);
// exact: tickExactlyOnce を使う（既定の btcpp は tickOnce）
std::unique_ptr<Engine> make_btcpp(const Scenario& scenario, Model& model, const std::string& btcpp_xml, SimulatedClock& clock,
                                   RunResult& result, bool exact);

}  // namespace kodama_bench
