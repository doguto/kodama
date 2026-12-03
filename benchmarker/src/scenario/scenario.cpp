#include "scenario/scenario.hpp"

#include <yaml-cpp/yaml.h>

#include <cstdlib>
#include <filesystem>

namespace kodama_bench {

using kodama::Error;

double parse_duration_milliseconds(const std::string& raw_text, int* ticks) {
  std::string text;
  for (char character : raw_text)
    if (character != ' ') text += character;

  char* end = nullptr;
  double number = std::strtod(text.c_str(), &end);
  std::string unit(end);
  if (end == text.c_str()) throw Error("bad duration '" + raw_text + "'");

  if (unit == "ticks" || unit == "tick" || unit == "t") {
    if (!ticks) throw Error("ticks are not allowed here: '" + raw_text + "'");
    *ticks = (int)number;
    return -1;
  }

  if (unit == "s") return number * 1e3;
  if (unit == "ms") return number;
  if (unit == "us") return number * 1e-3;
  if (unit == "ns") return number * 1e-6;

  throw Error("bad duration unit in '" + raw_text + "' (use s, ms, us, ns or ticks)");
}

static kodama::Status status_of(const std::string& text) {
  if (text == "success" || text == "Success" || text == "SUCCESS") return kodama::Status::Success;
  if (text == "failure" || text == "Failure" || text == "FAILURE") return kodama::Status::Failure;
  throw Error("status must be success or failure: '" + text + "'");
}

static KeyValues key_values_of(const YAML::Node& node) {
  KeyValues out;
  for (auto entry = node.begin(); entry != node.end(); ++entry) {
    out.emplace_back(entry->first.as<std::string>(), entry->second.as<std::string>());
  }
  return out;
}

static bool glob(const char* pattern, const char* text) {
  if (!*pattern) return !*text;
  if (*pattern == '*') return glob(pattern + 1, text) || (*text && glob(pattern, text + 1));
  return *text == *pattern && glob(pattern + 1, text + 1);
}

static Rule rule_of(const YAML::Node& rule_node, const std::string& path) {
  Rule rule;
  if (!rule_node["match"]) throw Error(path + ": each node rule needs 'match'");

  rule.match = rule_node["match"].as<std::string>();
  if (rule_node["where"]) rule.where = key_values_of(rule_node["where"]);

  Behavior& behavior = rule.behavior;

  // halt されるまで Running
  if (rule_node["running"] && rule_node["running"].as<std::string>() == "forever") {
    behavior.wait = Behavior::Wait::Duration;
    behavior.milliseconds = 1e300;
  } else if (rule_node["running"]) {
    int ticks = -1;
    double milliseconds = parse_duration_milliseconds(rule_node["running"].as<std::string>(), &ticks);
    if (ticks >= 0) {
      behavior.wait = Behavior::Wait::Ticks;
      behavior.ticks = ticks;
    } else {
      behavior.wait = Behavior::Wait::Duration;
      behavior.milliseconds = milliseconds;
    }
  }

  if (rule_node["until"]) {
    behavior.wait = Behavior::Wait::Until;
    behavior.until = rule_node["until"].as<std::string>();
  }
  if (rule_node["immediate"] && rule_node["immediate"].as<bool>()) behavior.wait = Behavior::Wait::None;
  if (rule_node["timeout"]) behavior.timeout_milliseconds = parse_duration_milliseconds(rule_node["timeout"].as<std::string>());
  if (rule_node["then"]) behavior.then = status_of(rule_node["then"].as<std::string>());

  if (rule_node["outputs"]) {
    for (auto entry = rule_node["outputs"].begin(); entry != rule_node["outputs"].end(); ++entry) {
      std::vector<std::string> values;
      if (entry->second.IsSequence()) {
        for (auto value : entry->second) values.push_back(value.as<std::string>());
      } else {
        values.push_back(entry->second.as<std::string>());
      }
      behavior.outputs.emplace_back(entry->first.as<std::string>(), std::move(values));
    }
  }

  if (rule_node["cost"]) behavior.cost_microseconds = parse_duration_milliseconds(rule_node["cost"].as<std::string>()) * 1e3;

  return rule;
}

static Threshold threshold_of(std::string key, const std::string& value, const std::string& path) {
  Threshold threshold;

  auto dot = key.find('.');
  if (dot != std::string::npos) {
    threshold.engine = key.substr(0, dot);
    key = key.substr(dot + 1);
  }
  threshold.metric = key;
  threshold.text = value;

  auto is_operator_character = [](char character) {
    return character == '<' || character == '>' || character == '=' || character == ' ';
  };
  size_t separator = 0;
  while (separator < value.size() && is_operator_character(value[separator])) separator++;

  for (char character : value.substr(0, separator))
    if (character != ' ') threshold.operation += character;

  const std::string& operation = threshold.operation;
  if (operation != "<" && operation != "<=" && operation != ">" && operation != ">=") {
    throw Error(path + ": threshold '" + value + "' needs < <= > >=");
  }

  std::string rest = value.substr(separator);
  if (!rest.empty() && rest.back() == '%') threshold.value = std::strtod(rest.c_str(), nullptr);
  else threshold.value = parse_duration_milliseconds(rest) * 1e6;  // ns

  return threshold;
}

Scenario Scenario::load(const std::string& path) {
  Scenario scenario;
  scenario.path = path;
  scenario.directory = std::filesystem::absolute(path).parent_path().string();

  YAML::Node document;
  try {
    document = YAML::LoadFile(path);
  } catch (const std::exception& error) {
    throw Error(path + ": " + error.what());
  }

  // ${VAR} を環境変数で置き換え、相対パスはシナリオのディレクトリから
  auto resolve_path = [&](std::string relative_path) {
    for (size_t begin; (begin = relative_path.find("${")) != std::string::npos;) {
      size_t end = relative_path.find('}', begin);
      if (end == std::string::npos) break;

      std::string name = relative_path.substr(begin + 2, end - begin - 2);
      const char* environment_value = std::getenv(name.c_str());
      if (!environment_value) throw Error(path + ": environment variable " + name + " is not set");

      relative_path.replace(begin, end - begin + 1, environment_value);
    }

    return std::filesystem::path(relative_path).is_absolute() ? relative_path : scenario.directory + "/" + relative_path;
  };

  auto tree_node = document["tree"];
  if (!tree_node) throw Error(path + ": 'tree' is required");

  if (tree_node["files"])
    for (auto file : tree_node["files"]) scenario.files.push_back(resolve_path(file.as<std::string>()));
  if (tree_node["file"]) scenario.files.push_back(resolve_path(tree_node["file"].as<std::string>()));
  if (scenario.files.empty()) throw Error(path + ": tree.files is required");

  if (!tree_node["main"]) throw Error(path + ": tree.main is required");
  scenario.main = tree_node["main"].as<std::string>();

  if (!document["models"]) throw Error(path + ": 'models' (TreeNodesModel XML) is required");
  scenario.models = resolve_path(document["models"].as<std::string>());

  if (document["variables"]) scenario.variables = key_values_of(document["variables"]);

  if (document["rate"]) {
    std::string rate_text = document["rate"].as<std::string>();
    scenario.rate_hertz = std::strtod(rate_text.c_str(), nullptr);
  }

  if (document["duration"]) {
    scenario.duration_seconds = parse_duration_milliseconds(document["duration"].as<std::string>()) / 1e3;
  }

  if (document["clock"]) {
    std::string clock_text = document["clock"].as<std::string>();
    if (clock_text != "virtual" && clock_text != "real") throw Error(path + ": clock must be virtual or real");
    scenario.virtual_clock = clock_text == "virtual";
  }

  if (document["engines"]) {
    scenario.engines.clear();
    for (auto engine_node : document["engines"]) scenario.engines.push_back(engine_node.as<std::string>());
  }

  if (document["rewrite"]) {
    for (auto rewrite_node : document["rewrite"]) {
      std::string rewrite_name = rewrite_node.as<std::string>();
      if (rewrite_name == "synchronous_infinite_repeat") scenario.fix_synchronous_repeat = true;
      else throw Error(path + ": unknown rewrite '" + rewrite_name + "' (synchronous_infinite_repeat)");
    }
  }

  if (document["inputs"]) {
    for (auto input_node : document["inputs"]) {
      Input input;
      input.at = parse_duration_milliseconds(input_node["at"].as<std::string>()) / 1e3;
      input.set = key_values_of(input_node["set"]);
      scenario.inputs.push_back(std::move(input));
    }
  }

  if (document["nodes"])
    for (auto rule_node : document["nodes"]) scenario.rules.push_back(rule_of(rule_node, path));

  if (document["thresholds"]) {
    for (auto entry = document["thresholds"].begin(); entry != document["thresholds"].end(); ++entry) {
      std::string key = entry->first.as<std::string>();

      if (key == "reached") {
        for (auto reached_node : entry->second) scenario.reached.push_back(reached_node.as<std::string>());
        continue;
      }

      if (key == "trace_match") {
        scenario.require_trace_match = entry->second.as<bool>();
        continue;
      }

      scenario.thresholds.push_back(threshold_of(key, entry->second.as<std::string>(), path));
    }
  }

  return scenario;
}

Behavior Scenario::behavior_of(const std::string& type,
                               const std::function<const std::string*(const std::string&)>& attribute) const {
  Behavior out;

  for (auto& rule : rules) {
    if (!glob(rule.match.c_str(), type.c_str())) continue;

    bool ok = true;
    for (auto& [attribute_pattern, value_pattern] : rule.where) {
      const std::string* actual = attribute(attribute_pattern);
      ok &= actual && *actual == value_pattern;
    }
    if (!ok) continue;

    const Behavior& behavior = rule.behavior;
    if (!out.wait && behavior.wait) {
      out.wait = behavior.wait;
      out.ticks = behavior.ticks;
      out.milliseconds = behavior.milliseconds;
      out.until = behavior.until;
    }
    if (!out.timeout_milliseconds && behavior.timeout_milliseconds) out.timeout_milliseconds = behavior.timeout_milliseconds;
    if (!out.then && behavior.then) out.then = behavior.then;

    for (auto& entry : behavior.outputs) {
      bool have = false;
      for (auto& output : out.outputs) have |= output.first == entry.first;
      if (!have) out.outputs.push_back(entry);
    }

    if (!out.cost_microseconds && behavior.cost_microseconds) out.cost_microseconds = behavior.cost_microseconds;
  }

  return out;
}

}  // namespace kodama_bench
