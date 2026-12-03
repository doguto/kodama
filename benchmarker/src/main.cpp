// kodama-bench: シナリオに沿ってツリーを動かし、kodama と BehaviorTree.CPP を比べる
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#include <kodama/core/status.hpp>

#include "convert/convert.hpp"
#include "engines/engine.hpp"

using namespace kodama_bench;
using SteadyClock = std::chrono::steady_clock;

namespace {

struct Percentiles {
  double mean = 0, percentile_50 = 0, percentile_90 = 0, percentile_99 = 0, percentile_999 = 0, max = 0;
};

Percentiles percentiles(std::vector<float> samples) {
  Percentiles summary;
  if (samples.empty()) return summary;

  std::sort(samples.begin(), samples.end());

  double sum = 0;
  for (float sample : samples) sum += sample;

  auto at_fraction = [&](double fraction) {
    return samples[std::min(samples.size() - 1, (size_t)(fraction * (double)samples.size()))];
  };

  summary.mean = sum / (double)samples.size();
  summary.percentile_50 = at_fraction(.5);
  summary.percentile_90 = at_fraction(.9);
  summary.percentile_99 = at_fraction(.99);
  summary.percentile_999 = at_fraction(.999);
  summary.max = samples.back();
  return summary;
}

std::string format_duration(double nanoseconds) {
  char buffer[32];
  if (nanoseconds < 1e3) std::snprintf(buffer, sizeof buffer, "%.0f ns", nanoseconds);
  else if (nanoseconds < 1e6) std::snprintf(buffer, sizeof buffer, "%.1f µs", nanoseconds / 1e3);
  else std::snprintf(buffer, sizeof buffer, "%.2f ms", nanoseconds / 1e6);
  return buffer;
}

void run(const Scenario& scenario, Engine& engine, SimulatedClock& clock, RunResult& result, bool timeline) {
  const long tick_count = std::lround(scenario.duration_seconds * scenario.rate_hertz);
  const double period = 1.0 / scenario.rate_hertz;

  size_t next_input = 0;
  std::vector<Scenario::Input> inputs = scenario.inputs;
  std::stable_sort(inputs.begin(), inputs.end(), [](auto& first, auto& second) { return first.at < second.at; });

  result.tick_nanoseconds.reserve(tick_count);

  const auto base = SteadyClock::now();
  // 0 から始めない（期限の計算を素直にするため）
  clock.virtual_time = kodama::Clock::time_point{} + std::chrono::hours(1);
  const auto virtual_base = clock.virtual_time;

  for (long index = 0; index < tick_count; index++) {
    const double time = (double)index * period;

    if (clock.is_virtual) {
      clock.virtual_time = virtual_base + std::chrono::nanoseconds((int64_t)(time * 1e9));
    } else {
      auto due = base + std::chrono::nanoseconds((int64_t)(time * 1e9));
      std::this_thread::sleep_until(due);
      result.jitter_nanoseconds.push_back((float)std::chrono::duration<double, std::nano>(SteadyClock::now() - due).count());
    }

    while (next_input < inputs.size() && inputs[next_input].at <= time + 1e-12) {
      for (auto& [input_name, input_value] : inputs[next_input].set) engine.apply(input_name, input_value);
      next_input++;
    }

    leaf_ticks_this_tick = 0;
    auto started_at = SteadyClock::now();
    kodama::Status status;
    try {
      status = engine.tick();
    } catch (const kodama::Error& error) {
      throw kodama::Error(result.engine + " at " + std::to_string(time) + "s: " + error.what());
    }
    result.tick_nanoseconds.push_back((float)std::chrono::duration<double, std::nano>(SteadyClock::now() - started_at).count());
    result.ticks++;

    if (timeline) engine.after_tick(time, result);

    // 本番の runner と同じく、ツリーが終わったら止める
    if (status != kodama::Status::Running) {
      (status == kodama::Status::Success ? result.success : result.failure)++;
      result.finish_seconds = time;
      break;
    }
  }

  engine.finish(result);
}

bool compare(double limit, const std::string& operation, double value) {
  if (operation == "<") return limit < value;
  if (operation == "<=") return limit <= value;
  if (operation == ">") return limit > value;
  return limit >= value;
}

}  // namespace

int main(int argument_count, char** arguments) {
  std::string path;
  bool timeline = false, list_unreached = false;
  std::vector<std::string> only;

  for (int index = 1; index < argument_count; index++) {
    std::string argument = arguments[index];
    if (argument == "--timeline") timeline = true;
    else if (argument == "--unreached") list_unreached = true;
    else if (argument == "--log") log_leaves = true;
    else if (argument == "--engine" && index + 1 < argument_count) only.push_back(arguments[++index]);
    else if (argument == "--dump-kodama") only.push_back("dump");
    else path = argument;
  }

  if (path.empty()) {
    std::fprintf(stderr, "usage: kodama-bench <scenario.yaml> [--engine kodama|btcpp] [--timeline] [--unreached] [--dump-kodama]\n");
    return 2;
  }

  try {
    Scenario scenario = Scenario::load(path);
    Model model;
    model.load(scenario.models);
    Converted converted = convert(scenario, model);

    if (std::find(only.begin(), only.end(), "dump") != only.end()) {
      std::fputs(converted.kodama_xml.c_str(), stdout);
      return 0;
    }

    std::vector<std::string> engines = only.empty() ? scenario.engines : only;
    std::vector<RunResult> results;
    for (auto& name : engines) {
      RunResult result;
      result.engine = name;

      SimulatedClock clock;
      clock.is_virtual = scenario.virtual_clock;

      std::unique_ptr<Engine> engine;
      if (name == "kodama") engine = make_kodama(scenario, model, converted.kodama_xml, clock, result);
      else if (name == "btcpp") engine = make_btcpp(scenario, model, converted.btcpp_xml, clock, result, false);
      else if (name == "btcpp-exact") engine = make_btcpp(scenario, model, converted.btcpp_xml, clock, result, true);
      else throw kodama::Error("unknown engine '" + name + "'");

      run(scenario, *engine, clock, result, timeline && name == "kodama");
      results.push_back(std::move(result));
    }

    // ---- まとめ
    std::printf(
        "\n  scenario  %s\n  tree      %s  (%zu file%s)\n  run       %.1fs @ %.0f Hz, %s clock\n",
        scenario.path.c_str(),
        scenario.main.c_str(),
        scenario.files.size(),
        scenario.files.size() > 1 ? "s" : "",
        scenario.duration_seconds,
        scenario.rate_hertz,
        scenario.virtual_clock ? "virtual" : "real");
    for (auto& note : converted.notes) std::printf("  note      %s\n", note.c_str());

    std::printf("\n  %-14s", "");
    for (auto& result : results) std::printf("%18s", result.engine.c_str());
    std::printf("\n");

    auto row = [&](const char* label, auto format) {
      std::printf("  %-14s", label);
      for (auto& result : results) std::printf("%18s", format(result).c_str());
      std::printf("\n");
    };

    std::vector<Percentiles> percentiles_list;
    for (auto& result : results) percentiles_list.push_back(percentiles(result.tick_nanoseconds));
    auto percentiles_of = [&](const RunResult& result) -> const Percentiles& {
      return percentiles_list[(size_t)(&result - results.data())];
    };

    row("build", [](const RunResult& result) { return format_duration(result.build_milliseconds * 1e6); });
    row("ticks", [](const RunResult& result) { return std::to_string(result.ticks); });
    row("tick mean", [&](const RunResult& result) { return format_duration(percentiles_of(result).mean); });
    row("tick p50", [&](const RunResult& result) { return format_duration(percentiles_of(result).percentile_50); });
    row("tick p90", [&](const RunResult& result) { return format_duration(percentiles_of(result).percentile_90); });
    row("tick p99", [&](const RunResult& result) { return format_duration(percentiles_of(result).percentile_99); });
    row("tick p99.9", [&](const RunResult& result) { return format_duration(percentiles_of(result).percentile_999); });
    row("tick max", [&](const RunResult& result) { return format_duration(percentiles_of(result).max); });

    if (!scenario.virtual_clock) {
      row("jitter p99", [](const RunResult& result) {
        return format_duration(percentiles(result.jitter_nanoseconds).percentile_99);
      });
    }

    row("coverage", [](const RunResult& result) {
      char buffer[48];
      std::snprintf(
          buffer,
          sizeof buffer,
          "%.1f%% (%zu/%zu)",
          100.0 * (double)result.reached_nodes / (double)std::max<size_t>(result.nodes, 1),
          result.reached_nodes,
          result.nodes);
      return std::string(buffer);
    });

    row("leaf ticks", [](const RunResult& result) { return std::to_string(result.trace.size()); });

    row("finished", [](const RunResult& result) {
      if (result.finish_seconds < 0) return std::string("running");

      char buffer[48];
      std::snprintf(buffer, sizeof buffer, "%s @ %.2fs", result.success ? "Success" : "Failure", result.finish_seconds);
      return std::string(buffer);
    });

    // 葉が同じ順に tick されたか
    bool trace_ok = true;
    for (size_t row_index = 1; row_index < results.size(); row_index++) {
      auto& first_column = results[0].trace;
      auto& second_column = results[row_index].trace;
      const std::string& first_engine = results[0].engine;
      const std::string& second_engine = results[row_index].engine;

      size_t difference = 0;
      while (difference < first_column.size() && difference < second_column.size() &&
             std::strcmp(first_column[difference], second_column[difference]) == 0) {
        difference++;
      }
      bool same = difference == first_column.size() && difference == second_column.size();

      // tickExactlyOnce は Repeat などの周回を tick ごとに分けるので、順番は同じでもタイミングがずれる。合否には含めない
      if (second_engine != "btcpp-exact") trace_ok &= same;

      if (same) {
        std::printf("\n  trace     %s = %s (%zu leaf ticks)\n", first_engine.c_str(), second_engine.c_str(), first_column.size());
        continue;
      }

      std::printf(
          "\n  trace     %s != %s at leaf tick %zu%s\n",
          first_engine.c_str(),
          second_engine.c_str(),
          difference,
          second_engine == "btcpp-exact" ? "  (expected: tickExactlyOnce splits Repeat loops across ticks)" : "");

      for (size_t column = difference > 3 ? difference - 3 : 0; column < difference + 4; column++) {
        std::printf(
            "            %6zu  %-34s %s\n",
            column,
            column < first_column.size() ? first_column[column] : "-",
            column < second_column.size() ? second_column[column] : "-");
      }
    }

    if (timeline) {
      for (auto& result : results) {
        if (result.timeline.empty()) continue;

        std::printf("\n  timeline (%s)\n", result.engine.c_str());
        for (auto& [time, what] : result.timeline) std::printf("    %8.3fs  %s\n", time, what.empty() ? "(idle)" : what.c_str());
      }
    }

    if (list_unreached) {
      for (auto& result : results) {
        std::printf("\n  unreached leaves (%s, %zu)\n", result.engine.c_str(), result.unreached.size());
        for (auto& unreached : result.unreached) std::printf("    %s\n", unreached.c_str());
      }
    }

    // ---- しきい値
    bool ok = true;
    std::printf("\n");

    for (auto& threshold : scenario.thresholds) {
      for (size_t row_index = 0; row_index < results.size(); row_index++) {
        auto& result = results[row_index];
        if (!threshold.engine.empty() && threshold.engine != result.engine) continue;

        const Percentiles& summary = percentiles_list[row_index];
        double value;
        if (threshold.metric == "tick_mean") value = summary.mean;
        else if (threshold.metric == "tick_p50") value = summary.percentile_50;
        else if (threshold.metric == "tick_p90") value = summary.percentile_90;
        else if (threshold.metric == "tick_p99") value = summary.percentile_99;
        else if (threshold.metric == "tick_p999") value = summary.percentile_999;
        else if (threshold.metric == "tick_max") value = summary.max;
        else if (threshold.metric == "jitter_p99") value = percentiles(result.jitter_nanoseconds).percentile_99;
        else if (threshold.metric == "coverage") value = 100.0 * (double)result.reached_nodes / (double)std::max<size_t>(result.nodes, 1);
        else throw kodama::Error("unknown threshold metric '" + threshold.metric + "'");

        bool pass = compare(value, threshold.operation, threshold.value);
        ok &= pass;

        std::string shown = threshold.metric == "coverage" ? std::to_string((int)std::lround(value)) + "%" : format_duration(value);
        std::printf(
            "  %s %s.%s %s  (%s)\n",
            pass ? "✓" : "✗",
            result.engine.c_str(),
            threshold.metric.c_str(),
            threshold.text.c_str(),
            shown.c_str());
      }
    }

    for (auto& expected_name : scenario.reached) {
      for (auto& result : results) {
        bool pass = std::find(result.reached_names.begin(), result.reached_names.end(), expected_name) != result.reached_names.end();
        ok &= pass;
        std::printf("  %s %s reached %s\n", pass ? "✓" : "✗", result.engine.c_str(), expected_name.c_str());
      }
    }

    if (scenario.require_trace_match && results.size() >= 2) {
      ok &= trace_ok;
      std::printf("  %s trace_match\n", trace_ok ? "✓" : "✗");
    }

    std::printf("\n");
    return ok ? 0 : 1;
  } catch (const std::exception& error) {
    std::fprintf(stderr, "kodama-bench: %s\n", error.what());
    return 2;
  }
}
