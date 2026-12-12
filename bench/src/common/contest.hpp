#pragma once
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// 独自ロボコンのツリーの記述（trees/spec/scenarios/<name>.txt）. bench/scenarios/generate.py が書く.
// XML を読めないライブラリは、これを読んで同じ動きのツリーを組み立てる. 環境の変化（Event）はどのライブラリでも使う
namespace contest {

// 小さい順. ツリーの id は先頭を大文字にしたもの（shooter → Shooter）
inline const std::vector<std::string> names = { "shooter", "relay", "treasure", "factory", "team" };

inline bool is_contest(const std::string& group) { return std::find(names.begin(), names.end(), group) != names.end(); }

// 整数か変数
struct Operand {
  bool is_key = false;
  std::string key;
  int64_t value = 0;
};

struct Condition {
  std::string key;
  std::string op;  // == != < <= > >=
  Operand value;
};

struct Assignment {
  std::string key;
  std::string op;  // = +=
  Operand value;
};

// kind: seq sel par guard if retry work wait try compute charge set
struct Node {
  std::string kind;
  std::vector<std::unique_ptr<Node>> children;
  std::vector<Condition> conditions;     // guard・if
  std::vector<Assignment> assignments;   // set
  int64_t number = 0;                    // retry の回数、wait の budget、try の ticks、compute の mod、charge の target
  Operand ticks, a, b;                   // work の ticks、compute の a・b
  std::string key;                       // work の hold（空なら無し）、wait の flag、compute の out、charge の level
};

struct Event {
  std::string kind;  // pulse set cycle clock drain
  std::string key;
  std::vector<int64_t> arguments;
};

struct Spec {
  std::string name;
  std::string score;
  std::vector<std::pair<std::string, int64_t>> variables;
  std::vector<Event> events;
  std::unique_ptr<Node> root;
};

namespace detail {

inline Operand operand(const std::string& token) {
  Operand out;
  if (!token.empty() && token[0] == '$') {
    out.is_key = true;
    out.key = token.substr(1);
  } else {
    out.value = std::stoll(token);
  }
  return out;
}

inline std::unique_ptr<Node> parse_node(std::istream& in) {
  std::string line;
  while (std::getline(in, line) && line.empty()) {}
  std::istringstream words(line);
  auto node = std::make_unique<Node>();
  words >> node->kind;
  std::string token;
  auto next = [&] {
    if (!(words >> token)) throw std::runtime_error("spec: short line: " + line);
    return token;
  };

  const std::string& kind = node->kind;
  if (kind == "seq" || kind == "sel" || kind == "par") {
    const int count = std::stoi(next());
    for (int index = 0; index < count; index++) node->children.push_back(parse_node(in));
  } else if (kind == "guard" || kind == "if") {
    const int count = std::stoi(next());
    for (int index = 0; index < count; index++) {
      Condition condition;
      condition.key = next();
      condition.op = next();
      condition.value = operand(next());
      node->conditions.push_back(condition);
    }
    node->children.push_back(parse_node(in));
  } else if (kind == "retry") {
    node->number = std::stoll(next());
    node->children.push_back(parse_node(in));
  } else if (kind == "work") {
    node->ticks = operand(next());
    node->key = next();
    if (node->key == "-") node->key.clear();
  } else if (kind == "wait") {
    node->key = next();
    node->number = std::stoll(next());
  } else if (kind == "try") {
    node->number = std::stoll(next());
  } else if (kind == "compute") {
    node->key = next();
    node->a = operand(next());
    node->b = operand(next());
    node->number = std::stoll(next());
  } else if (kind == "charge") {
    node->key = next();
    node->number = std::stoll(next());
  } else if (kind == "set") {
    const int count = std::stoi(next());
    for (int index = 0; index < count; index++) {
      Assignment assignment;
      assignment.key = next();
      assignment.op = next();
      assignment.value = operand(next());
      node->assignments.push_back(assignment);
    }
  } else {
    throw std::runtime_error("spec: unknown node: " + line);
  }
  return node;
}

}  // namespace detail

inline Spec load(const std::string& name) {
  const std::string path = std::string(BENCH_TREE_DIRECTORY) + "/spec/scenarios/" + name + ".txt";
  std::ifstream in(path);
  if (!in) throw std::runtime_error("spec: cannot open " + path);

  Spec spec;
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream words(line);
    std::string head;
    words >> head;
    if (head == "contest") {
      words >> spec.name;
    } else if (head == "score") {
      words >> spec.score;
    } else if (head == "var") {
      std::string key;
      int64_t value;
      words >> key >> value;
      spec.variables.emplace_back(key, value);
    } else if (head == "event") {
      Event event;
      words >> event.kind >> event.key;
      int64_t value;
      while (words >> value) event.arguments.push_back(value);
      spec.events.push_back(event);
    } else if (head == "tree") {
      spec.root = detail::parse_node(in);
      break;
    }
  }
  return spec;
}

// c 回目のセンサ更新で、環境が変数を書き換える. get・set はツリーの変数を読み書きする
template <class Get, class Set>
void apply_events(const std::vector<Event>& events, int64_t change, Get&& get, Set&& set) {
  for (const Event& event : events) {
    const auto& argument = event.arguments;
    if (event.kind == "pulse") {
      const int64_t phase = ((change - argument[1]) % argument[0] + argument[0]) % argument[0];
      set(event.key, phase < argument[2] ? 1 : 0);
    } else if (event.kind == "set") {
      if (((change - argument[1]) % argument[0] + argument[0]) % argument[0] == 0) set(event.key, argument[2]);
    } else if (event.kind == "cycle") {
      const int64_t count = static_cast<int64_t>(argument.size()) - 1;
      set(event.key, argument[1 + (change / argument[0]) % count]);
    } else if (event.kind == "clock") {
      set(event.key, change % argument[0]);
    } else if (event.kind == "drain") {
      set(event.key, std::max(argument[1], get(event.key) - argument[0]));
    }
  }
}

// 比較. XML を読めないライブラリの葉は、組み立てるときに Op に変えておく
enum class Op { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };

inline Op op_of(const std::string& text) {
  if (text == "==") return Op::Equal;
  if (text == "!=") return Op::NotEqual;
  if (text == "<") return Op::Less;
  if (text == "<=") return Op::LessEqual;
  if (text == ">") return Op::Greater;
  return Op::GreaterEqual;
}

inline bool compare(int64_t left, Op op, int64_t right) {
  switch (op) {
    case Op::Equal: return left == right;
    case Op::NotEqual: return left != right;
    case Op::Less: return left < right;
    case Op::LessEqual: return left <= right;
    case Op::Greater: return left > right;
    case Op::GreaterEqual: return left >= right;
  }
  return false;
}

}  // namespace contest
