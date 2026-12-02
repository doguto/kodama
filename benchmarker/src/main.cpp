// kodama-bench: シナリオに沿ってツリーを動かし、kodama と BehaviorTree.CPP を比べる
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#include <kodama/core/status.hpp>

#include "convert/convert.hpp"
#include "engines/engine.hpp"

using namespace kb;
using Clk = std::chrono::steady_clock;

namespace {

struct Pct {
  double mean = 0, p50 = 0, p90 = 0, p99 = 0, p999 = 0, max = 0;
};
Pct pct(std::vector<float> v) {
  Pct p;
  if (v.empty()) return p;
  std::sort(v.begin(), v.end());
  double s = 0;
  for (float x : v) s += x;
  auto q = [&](double f) { return v[std::min(v.size() - 1, (size_t)(f * (double)v.size()))]; };
  p.mean = s / (double)v.size();
  p.p50 = q(.5), p.p90 = q(.9), p.p99 = q(.99), p.p999 = q(.999), p.max = v.back();
  return p;
}
std::string dur(double ns) {
  char b[32];
  if (ns < 1e3) std::snprintf(b, sizeof b, "%.0f ns", ns);
  else if (ns < 1e6) std::snprintf(b, sizeof b, "%.1f µs", ns / 1e3);
  else std::snprintf(b, sizeof b, "%.2f ms", ns / 1e6);
  return b;
}

void run(const Scenario& sc, Engine& e, SimClock& clock, RunResult& r, bool timeline) {
  const long n = std::lround(sc.duration_s * sc.rate_hz);
  const double period = 1.0 / sc.rate_hz;
  size_t next_input = 0;
  std::vector<Scenario::Input> inputs = sc.inputs;
  std::stable_sort(inputs.begin(), inputs.end(), [](auto& a, auto& b) { return a.at < b.at; });
  r.tick_ns.reserve(n);
  const auto base = Clk::now();
  clock.vt = kodama::Clock::time_point{} + std::chrono::hours(1);  // 0 から始めない（期限の計算を素直にするため）
  const auto vbase = clock.vt;
  for (long i = 0; i < n; i++) {
    const double t = (double)i * period;
    if (clock.virt) {
      clock.vt = vbase + std::chrono::nanoseconds((int64_t)(t * 1e9));
    } else {
      auto due = base + std::chrono::nanoseconds((int64_t)(t * 1e9));
      std::this_thread::sleep_until(due);
      r.jitter_ns.push_back((float)std::chrono::duration<double, std::nano>(Clk::now() - due).count());
    }
    while (next_input < inputs.size() && inputs[next_input].at <= t + 1e-12) {
      for (auto& [k, v] : inputs[next_input].set) e.apply(k, v);
      next_input++;
    }
    g_leaf_ticks_this_tick = 0;
    auto a = Clk::now();
    kodama::Status s;
    try {
      s = e.tick();
    } catch (const kodama::Error& ex) {
      throw kodama::Error(r.engine + " at " + std::to_string(t) + "s: " + ex.what());
    }
    r.tick_ns.push_back((float)std::chrono::duration<double, std::nano>(Clk::now() - a).count());
    r.ticks++;
    if (timeline) e.after_tick(t, r);
    if (s != kodama::Status::Running) {
      (s == kodama::Status::Success ? r.success : r.failure)++;
      r.finish_s = t;
      break;  // ツリーが終わったら止める（本番の runner と同じ）
    }
  }
  e.finish(r);
}

bool cmp(double v, const std::string& op, double x) {
  if (op == "<") return v < x;
  if (op == "<=") return v <= x;
  if (op == ">") return v > x;
  return v >= x;
}

}  // namespace

int main(int argc, char** argv) {
  std::string path;
  bool timeline = false, list_unreached = false;
  std::vector<std::string> only;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--timeline") timeline = true;
    else if (a == "--unreached") list_unreached = true;
    else if (a == "--log") g_log_leaves = true;
    else if (a == "--engine" && i + 1 < argc) only.push_back(argv[++i]);
    else if (a == "--dump-kodama") only.push_back("dump");
    else path = a;
  }
  if (path.empty()) {
    std::fprintf(stderr, "usage: kodama-bench <scenario.yaml> [--engine kodama|btcpp] [--timeline] [--unreached] [--dump-kodama]\n");
    return 2;
  }
  try {
    Scenario sc = Scenario::load(path);
    Model model;
    model.load(sc.models);
    Converted conv = convert(sc, model);
    if (std::find(only.begin(), only.end(), "dump") != only.end()) {
      std::fputs(conv.kodama_xml.c_str(), stdout);
      return 0;
    }
    std::vector<std::string> engines = only.empty() ? sc.engines : only;
    std::vector<RunResult> results;
    for (auto& name : engines) {
      RunResult r;
      r.engine = name;
      SimClock clock;
      clock.virt = sc.virtual_clock;
      std::unique_ptr<Engine> e;
      if (name == "kodama") e = make_kodama(sc, model, conv.kodama_xml, clock, r);
      else if (name == "btcpp") e = make_btcpp(sc, model, conv.btcpp_xml, clock, r, false);
      else if (name == "btcpp-exact") e = make_btcpp(sc, model, conv.btcpp_xml, clock, r, true);
      else throw kodama::Error("unknown engine '" + name + "'");
      run(sc, *e, clock, r, timeline && name == "kodama");
      results.push_back(std::move(r));
    }

    // ---- まとめ
    std::printf("\n  scenario  %s\n  tree      %s  (%zu file%s)\n  run       %.1fs @ %.0f Hz, %s clock\n", sc.path.c_str(),
                sc.main.c_str(), sc.files.size(), sc.files.size() > 1 ? "s" : "", sc.duration_s, sc.rate_hz,
                sc.virtual_clock ? "virtual" : "real");
    for (auto& n : conv.notes) std::printf("  note      %s\n", n.c_str());
    std::printf("\n  %-14s", "");
    for (auto& r : results) std::printf("%18s", r.engine.c_str());
    std::printf("\n");
    auto row = [&](const char* label, auto f) {
      std::printf("  %-14s", label);
      for (auto& r : results) std::printf("%18s", f(r).c_str());
      std::printf("\n");
    };
    std::vector<Pct> P;
    for (auto& r : results) P.push_back(pct(r.tick_ns));
    auto pi = [&](const RunResult& r) -> const Pct& { return P[(size_t)(&r - results.data())]; };
    row("build", [](const RunResult& r) { return dur(r.build_ms * 1e6); });
    row("ticks", [](const RunResult& r) { return std::to_string(r.ticks); });
    row("tick mean", [&](const RunResult& r) { return dur(pi(r).mean); });
    row("tick p50", [&](const RunResult& r) { return dur(pi(r).p50); });
    row("tick p90", [&](const RunResult& r) { return dur(pi(r).p90); });
    row("tick p99", [&](const RunResult& r) { return dur(pi(r).p99); });
    row("tick p99.9", [&](const RunResult& r) { return dur(pi(r).p999); });
    row("tick max", [&](const RunResult& r) { return dur(pi(r).max); });
    if (!sc.virtual_clock) row("jitter p99", [](const RunResult& r) { return dur(pct(r.jitter_ns).p99); });
    row("coverage", [](const RunResult& r) {
      char b[48];
      std::snprintf(b, sizeof b, "%.1f%% (%zu/%zu)", 100.0 * (double)r.reached_nodes / (double)std::max<size_t>(r.nodes, 1),
                    r.reached_nodes, r.nodes);
      return std::string(b);
    });
    row("leaf ticks", [](const RunResult& r) { return std::to_string(r.trace.size()); });
    row("finished", [](const RunResult& r) {
      if (r.finish_s < 0) return std::string("running");
      char b[48];
      std::snprintf(b, sizeof b, "%s @ %.2fs", r.success ? "Success" : "Failure", r.finish_s);
      return std::string(b);
    });

    // 葉が同じ順に tick されたか
    bool trace_ok = true;
    for (size_t k = 1; k < results.size(); k++) {
      auto& a = results[0].trace;
      auto& b = results[k].trace;
      size_t d = 0;
      while (d < a.size() && d < b.size() && std::strcmp(a[d], b[d]) == 0) d++;
      bool same = d == a.size() && d == b.size();
      // tickExactlyOnce は Repeat などの周回を tick ごとに分けるので、順番は同じでもタイミングがずれる。合否には含めない
      if (results[k].engine != "btcpp-exact") trace_ok &= same;
      if (same) {
        std::printf("\n  trace     %s = %s (%zu leaf ticks)\n", results[0].engine.c_str(), results[k].engine.c_str(), a.size());
      } else {
        std::printf("\n  trace     %s != %s at leaf tick %zu%s\n", results[0].engine.c_str(), results[k].engine.c_str(), d,
                    results[k].engine == "btcpp-exact" ? "  (expected: tickExactlyOnce splits Repeat loops across ticks)" : "");
        for (size_t j = d > 3 ? d - 3 : 0; j < d + 4; j++)
          std::printf("            %6zu  %-34s %s\n", j, j < a.size() ? a[j] : "-", j < b.size() ? b[j] : "-");
      }
    }

    if (timeline)
      for (auto& r : results)
        if (!r.timeline.empty()) {
          std::printf("\n  timeline (%s)\n", r.engine.c_str());
          for (auto& [t, w] : r.timeline) std::printf("    %8.3fs  %s\n", t, w.empty() ? "(idle)" : w.c_str());
        }
    if (list_unreached)
      for (auto& r : results) {
        std::printf("\n  unreached leaves (%s, %zu)\n", r.engine.c_str(), r.unreached.size());
        for (auto& u : r.unreached) std::printf("    %s\n", u.c_str());
      }

    // ---- しきい値
    bool ok = true;
    std::printf("\n");
    for (auto& th : sc.thresholds)
      for (size_t k = 0; k < results.size(); k++) {
        auto& r = results[k];
        if (!th.engine.empty() && th.engine != r.engine) continue;
        const Pct& p = P[k];
        double v;
        if (th.metric == "tick_mean") v = p.mean;
        else if (th.metric == "tick_p50") v = p.p50;
        else if (th.metric == "tick_p90") v = p.p90;
        else if (th.metric == "tick_p99") v = p.p99;
        else if (th.metric == "tick_p999") v = p.p999;
        else if (th.metric == "tick_max") v = p.max;
        else if (th.metric == "jitter_p99") v = pct(r.jitter_ns).p99;
        else if (th.metric == "coverage") v = 100.0 * (double)r.reached_nodes / (double)std::max<size_t>(r.nodes, 1);
        else throw kodama::Error("unknown threshold metric '" + th.metric + "'");
        bool pass = cmp(v, th.op, th.value);
        ok &= pass;
        std::string shown = th.metric == "coverage" ? std::to_string((int)std::lround(v)) + "%" : dur(v);
        std::printf("  %s %s.%s %s  (%s)\n", pass ? "✓" : "✗", r.engine.c_str(), th.metric.c_str(), th.text.c_str(),
                    shown.c_str());
      }
    for (auto& want : sc.reached)
      for (auto& r : results) {
        bool pass = std::find(r.reached_names.begin(), r.reached_names.end(), want) != r.reached_names.end();
        ok &= pass;
        std::printf("  %s %s reached %s\n", pass ? "✓" : "✗", r.engine.c_str(), want.c_str());
      }
    if (sc.require_trace_match && results.size() >= 2) {
      ok &= trace_ok;
      std::printf("  %s trace_match\n", trace_ok ? "✓" : "✗");
    }
    std::printf("\n");
    return ok ? 0 : 1;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "kodama-bench: %s\n", e.what());
    return 2;
  }
}
