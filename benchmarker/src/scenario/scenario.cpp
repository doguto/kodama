#include "scenario/scenario.hpp"

#include <yaml-cpp/yaml.h>

#include <cstdlib>
#include <filesystem>

namespace kb {

using kodama::Error;

double parse_duration_ms(const std::string& s0, int* ticks) {
  std::string s;
  for (char c : s0)
    if (c != ' ') s += c;
  char* end = nullptr;
  double v = std::strtod(s.c_str(), &end);
  std::string u(end);
  if (end == s.c_str()) throw Error("bad duration '" + s0 + "'");
  if (u == "ticks" || u == "tick" || u == "t") {
    if (!ticks) throw Error("ticks are not allowed here: '" + s0 + "'");
    *ticks = (int)v;
    return -1;
  }
  if (u == "s") return v * 1e3;
  if (u == "ms") return v;
  if (u == "us") return v * 1e-3;
  if (u == "ns") return v * 1e-6;
  throw Error("bad duration unit in '" + s0 + "' (use s, ms, us, ns or ticks)");
}

static kodama::Status status_of(const std::string& s) {
  if (s == "success" || s == "Success" || s == "SUCCESS") return kodama::Status::Success;
  if (s == "failure" || s == "Failure" || s == "FAILURE") return kodama::Status::Failure;
  throw Error("status must be success or failure: '" + s + "'");
}

static KV kv_of(const YAML::Node& n) {
  KV out;
  for (auto it = n.begin(); it != n.end(); ++it) out.emplace_back(it->first.as<std::string>(), it->second.as<std::string>());
  return out;
}

static bool glob(const char* p, const char* s) {
  if (!*p) return !*s;
  if (*p == '*') return glob(p + 1, s) || (*s && glob(p, s + 1));
  return *s == *p && glob(p + 1, s + 1);
}

Scenario Scenario::load(const std::string& path) {
  Scenario sc;
  sc.path = path;
  sc.dir = std::filesystem::absolute(path).parent_path().string();
  YAML::Node y;
  try {
    y = YAML::LoadFile(path);
  } catch (const std::exception& e) {
    throw Error(path + ": " + e.what());
  }
  // ${VAR} を環境変数で置き換え、相対パスはシナリオのディレクトリから
  auto rel = [&](std::string p) {
    for (size_t i; (i = p.find("${")) != std::string::npos;) {
      size_t j = p.find('}', i);
      if (j == std::string::npos) break;
      std::string name = p.substr(i + 2, j - i - 2);
      const char* v = std::getenv(name.c_str());
      if (!v) throw Error(path + ": environment variable " + name + " is not set");
      p.replace(i, j - i + 1, v);
    }
    return std::filesystem::path(p).is_absolute() ? p : sc.dir + "/" + p;
  };
  auto t = y["tree"];
  if (!t) throw Error(path + ": 'tree' is required");
  if (t["files"])
    for (auto f : t["files"]) sc.files.push_back(rel(f.as<std::string>()));
  if (t["file"]) sc.files.push_back(rel(t["file"].as<std::string>()));
  if (sc.files.empty()) throw Error(path + ": tree.files is required");
  if (!t["main"]) throw Error(path + ": tree.main is required");
  sc.main = t["main"].as<std::string>();
  if (!y["models"]) throw Error(path + ": 'models' (TreeNodesModel XML) is required");
  sc.models = rel(y["models"].as<std::string>());
  if (y["vars"]) sc.vars = kv_of(y["vars"]);
  if (y["rate"]) {
    std::string r = y["rate"].as<std::string>();
    sc.rate_hz = std::strtod(r.c_str(), nullptr);
  }
  if (y["duration"]) sc.duration_s = parse_duration_ms(y["duration"].as<std::string>()) / 1e3;
  if (y["clock"]) {
    std::string c = y["clock"].as<std::string>();
    if (c != "virtual" && c != "real") throw Error(path + ": clock must be virtual or real");
    sc.virtual_clock = c == "virtual";
  }
  if (y["engines"]) {
    sc.engines.clear();
    for (auto e : y["engines"]) sc.engines.push_back(e.as<std::string>());
  }
  if (y["rewrite"])
    for (auto w : y["rewrite"]) {
      std::string k = w.as<std::string>();
      if (k == "sync_infinite_repeat") sc.fix_sync_repeat = true;
      else throw Error(path + ": unknown rewrite '" + k + "' (sync_infinite_repeat)");
    }
  if (y["inputs"])
    for (auto in : y["inputs"]) {
      Input i;
      i.at = parse_duration_ms(in["at"].as<std::string>()) / 1e3;
      i.set = kv_of(in["set"]);
      sc.inputs.push_back(std::move(i));
    }
  if (y["nodes"])
    for (auto r : y["nodes"]) {
      Rule rule;
      if (!r["match"]) throw Error(path + ": each node rule needs 'match'");
      rule.match = r["match"].as<std::string>();
      if (r["where"]) rule.where = kv_of(r["where"]);
      Behavior& b = rule.b;
      if (r["running"] && r["running"].as<std::string>() == "forever") {  // halt されるまで Running
        b.wait = Behavior::Wait::Duration, b.ms = 1e300;
      } else if (r["running"]) {
        int ticks = -1;
        double ms = parse_duration_ms(r["running"].as<std::string>(), &ticks);
        if (ticks >= 0) b.wait = Behavior::Wait::Ticks, b.ticks = ticks;
        else b.wait = Behavior::Wait::Duration, b.ms = ms;
      }
      if (r["until"]) b.wait = Behavior::Wait::Until, b.until = r["until"].as<std::string>();
      if (r["immediate"] && r["immediate"].as<bool>()) b.wait = Behavior::Wait::None;
      if (r["timeout"]) b.timeout_ms = parse_duration_ms(r["timeout"].as<std::string>());
      if (r["then"]) b.then = status_of(r["then"].as<std::string>());
      if (r["outputs"])
        for (auto it = r["outputs"].begin(); it != r["outputs"].end(); ++it) {
          std::vector<std::string> vs;
          if (it->second.IsSequence())
            for (auto v : it->second) vs.push_back(v.as<std::string>());
          else
            vs.push_back(it->second.as<std::string>());
          b.outputs.emplace_back(it->first.as<std::string>(), std::move(vs));
        }
      if (r["cost"]) b.cost_us = parse_duration_ms(r["cost"].as<std::string>()) * 1e3;
      sc.rules.push_back(std::move(rule));
    }
  if (y["thresholds"])
    for (auto it = y["thresholds"].begin(); it != y["thresholds"].end(); ++it) {
      std::string key = it->first.as<std::string>();
      if (key == "reached") {
        for (auto r : it->second) sc.reached.push_back(r.as<std::string>());
        continue;
      }
      if (key == "trace_match") {
        sc.require_trace_match = it->second.as<bool>();
        continue;
      }
      Threshold th;
      auto dot = key.find('.');
      if (dot != std::string::npos) th.engine = key.substr(0, dot), key = key.substr(dot + 1);
      th.metric = key;
      std::string v = it->second.as<std::string>();
      th.text = v;
      size_t p = 0;
      while (p < v.size() && (v[p] == '<' || v[p] == '>' || v[p] == '=' || v[p] == ' ')) p++;
      for (char c : v.substr(0, p))
        if (c != ' ') th.op += c;
      if (th.op != "<" && th.op != "<=" && th.op != ">" && th.op != ">=") throw Error(path + ": threshold '" + v + "' needs < <= > >=");
      std::string rest = v.substr(p);
      if (!rest.empty() && rest.back() == '%') th.value = std::strtod(rest.c_str(), nullptr);
      else th.value = parse_duration_ms(rest) * 1e6;  // ns
      sc.thresholds.push_back(std::move(th));
    }
  return sc;
}

Behavior Scenario::behavior_of(const std::string& type,
                               const std::function<const std::string*(const std::string&)>& attr) const {
  Behavior out;
  for (auto& r : rules) {
    if (!glob(r.match.c_str(), type.c_str())) continue;
    bool ok = true;
    for (auto& [k, v] : r.where) {
      const std::string* a = attr(k);
      ok &= a && *a == v;
    }
    if (!ok) continue;
    const Behavior& b = r.b;
    if (!out.wait && b.wait) {
      out.wait = b.wait;
      out.ticks = b.ticks;
      out.ms = b.ms;
      out.until = b.until;
    }
    if (!out.timeout_ms && b.timeout_ms) out.timeout_ms = b.timeout_ms;
    if (!out.then && b.then) out.then = b.then;
    for (auto& kv : b.outputs) {
      bool have = false;
      for (auto& o : out.outputs) have |= o.first == kv.first;
      if (!have) out.outputs.push_back(kv);
    }
    if (!out.cost_us && b.cost_us) out.cost_us = b.cost_us;
  }
  return out;
}

}  // namespace kb
