// 独立した素朴な参照実装との差分テスト。ランダムなツリー・Action の振る舞い・
// ブラックボードの変更・仮想時計に対し、kodama が参照実装とまったく同じイベントログ
// （Action の start / tick / halt、Condition の評価、各 tick の根のステータス）を出すことを確認する。
// 最適化した木と、定義ファイルどおりの木の両方を確かめる。定義ファイルどおりの木では running_path も突き合わせる。
#include <kodama/kodama.hpp>
#include "builder/kind.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace kodama;
using namespace kodama::builder;

// Sync は Running を返さない SyncAction。Scripted と同じく、パターンどおりに結果を返して記録する
enum class LeafType { Scripted, Writer, Script, Constant, Sync };

// If・While・IfElse の条件の書き方
struct ConditionDescription {
  // 0 k > 0, 1 G(x: k), 2 !G(x: k), 3 G(x: k) || m > 0, 4 m > 0 && G(x: k), 5 true, 6 1 > 2, 7 G(x: リテラル)
  int form = 0;
  int key = 0, other_key = 0;
  int literal = 1;
};

struct Description {
  Kind kind = Kind::Action;
  int first_parameter = 0, second_parameter = 0;

  LeafType leaf = LeafType::Scripted;

  // Script: 0 なら k := first_parameter、1 なら k := -m
  int form = 0;

  // Scripted・Sync の id とパターン
  int id = 0;
  std::string pattern;

  // Writer・Script の書き先、Script の読み元、Switch の変数
  int key = 0, other_key = 0;

  // If・While・IfElse。If・While は second_parameter が 1 なら else="Success"
  ConditionDescription condition;

  std::vector<Description> children;
};

struct RandomTree {
  std::mt19937 random_engine;
  int leaf_id = 0;

  explicit RandomTree(uint32_t seed) : random_engine(seed) {}

  int random_below(int limit) { return (int)(random_engine() % (uint32_t)limit); }

  ConditionDescription condition() {
    ConditionDescription out;
    out.form = random_below(8);
    out.key = random_below(4);
    out.other_key = random_below(4);
    out.literal = random_below(2) ? 1 : -1;
    return out;
  }

  Description build(int depth) {
    Description description;
    int choice = depth <= 0 ? 0 : random_below(16);

    if (choice < 5) {
      int kind_choice = random_below(12);
      static const char* patterns[] = {"S", "F", "RS", "RRS", "RF", "R", "SRF", "RRRRS", "FS"};
      static const char* sync_patterns[] = {"S", "F", "SF", "FS", "SSF"};

      description.kind = Kind::Action;
      if (kind_choice < 5) {
        description.leaf = LeafType::Scripted;
        description.id = leaf_id++;
        description.pattern = patterns[random_below(9)];
      } else if (kind_choice < 6) {
        description.leaf = LeafType::Writer;
        description.key = random_below(4);
      } else if (kind_choice < 9) {
        description.kind = Kind::Script;
        description.leaf = LeafType::Script;
        description.form = random_below(2);
        description.first_parameter = random_below(3) - 1;
        description.key = random_below(4);
        description.other_key = random_below(4);
      } else if (kind_choice < 10) {
        description.kind = Kind::Script;
        description.leaf = LeafType::Constant;
        description.first_parameter = random_below(2);
      } else {
        // Action の枠を使わないので、Script と同じ扱い
        description.kind = Kind::Script;
        description.leaf = LeafType::Sync;
        description.id = leaf_id++;
        description.pattern = sync_patterns[random_below(5)];
      }

      return description;
    }

    static const Kind controls[] = {
        Kind::Sequence,
        Kind::SequenceWithMemory,
        Kind::Fallback,
        Kind::Parallel,
        Kind::ParallelAll,
        Kind::IfElse,
        Kind::Switch,
    };
    static const Kind decorators[] = {
        Kind::Inverter,
        Kind::ForceSuccess,
        Kind::ForceFailure,
        Kind::Repeat,
        Kind::Retry,
        Kind::KeepRunningUntilFailure,
        Kind::Timeout,
        Kind::Delay,
        Kind::If,
        Kind::While,
        Kind::While,
    };

    if (choice < 11) {
      description.kind = controls[random_below(7)];

      if (description.kind == Kind::Parallel) {
        description.first_parameter = random_below(3) - 1;
        description.second_parameter = random_below(3);
      }
      if (description.kind == Kind::ParallelAll) description.first_parameter = random_below(3) - 1;

      int child_total = 1 + random_below(4);
      // しきい値は子の数まで（超えると構築時エラー）
      if (description.kind == Kind::Parallel && description.second_parameter > child_total) description.second_parameter = child_total;
      if (description.kind == Kind::IfElse) {
        description.condition = condition();
        child_total = 2;
      }
      if (description.kind == Kind::Switch) {
        description.key = random_below(4);
        child_total = 3;
      }

      for (int index = 0; index < child_total; index++) description.children.push_back(build(depth - 1));
    } else {
      description.kind = decorators[random_below(11)];

      // While を無限にすると、Script だけの子が1 tick の中で回りきらない
      if (description.kind == Kind::Repeat || description.kind == Kind::Retry || description.kind == Kind::While) description.first_parameter = 1 + random_below(3);

      if (description.kind == Kind::If || description.kind == Kind::While) {
        description.condition = condition();
        description.second_parameter = random_below(2);
      }

      // 仮想時計は 1 tick に 1ms 進む。大きい値は発火しない
      static const int timeouts[] = {0, 1, 2, 3, 5, 1000000};
      if (description.kind == Kind::Timeout) description.first_parameter = timeouts[random_below(6)];
      if (description.kind == Kind::Delay) description.first_parameter = random_below(4);

      description.children.push_back(build(depth - 1));
    }

    return description;
  }
};

static std::string* log_output = nullptr;
static int global_values[4];  // 参照実装のブラックボード
static bool optimized = false;
static int writer_value = 0;
static int virtual_milliseconds = 0;

static Status scripted(const std::string& pattern, int id, int& step) {
  char character = pattern[step++ % pattern.size()];
  *log_output += "t" + std::to_string(id) + character + " ";

  return character == 'S' ? Status::Success : character == 'F' ? Status::Failure : Status::Running;
}

static bool guard(int value) {
  *log_output += "g" + std::to_string(value) + " ";
  return value > 0;
}

struct KodamaScripted : Action {
  In<int> id{this, "id"};
  In<std::string> pattern{this, "pattern"};
  int step = 0;

  void on_start() override { *log_output += "s" + std::to_string(*id) + " "; }

  Status on_tick() override { return scripted(*pattern, *id, step); }

  void on_halt() override {
    *log_output += "h" + std::to_string(*id) + " ";
    step = 0;
  }
};

struct KodamaSync : SyncAction {
  In<int> id{this, "id"};
  In<std::string> pattern{this, "pattern"};
  int step = 0;

  NodeResult tick() override { return done(scripted(*pattern, *id, step)); }
};

struct KodamaGuard : Condition {
  In<int> value{this, "x"};

  bool evaluate() override { return guard(*value); }
};

struct KodamaWriter : Action {
  Out<int> out{this, "out"};

  Status on_tick() override {
    out.set((++writer_value % 3) - 1);
    return Status::Success;
  }
};

static std::string condition_xml(const ConditionDescription& condition) {
  const std::string key = "k" + std::to_string(condition.key);
  const std::string other_key = "k" + std::to_string(condition.other_key);

  switch (condition.form) {
    case 0: return key + " &gt; 0";
    case 1: return "G(x: " + key + ")";
    case 2: return "!G(x: " + key + ")";
    case 3: return "G(x: " + key + ") || " + other_key + " &gt; 0";
    case 4: return other_key + " &gt; 0 &amp;&amp; G(x: " + key + ")";
    case 5: return "true";
    case 6: return "1 &gt; 2";
    default: return "G(x: " + std::to_string(condition.literal) + ")";
  }
}

static std::string kodama_xml(const Description& description) {
  const std::string key = "k" + std::to_string(description.key);

  if (description.kind == Kind::Action || description.kind == Kind::Script) {
    switch (description.leaf) {
      case LeafType::Scripted: return "<L id='" + std::to_string(description.id) + "' pattern='" + description.pattern + "'/>";
      case LeafType::Writer: return "<W out='{" + key + "}'/>";
      case LeafType::Script:
        if (description.form == 0) return "<Script code='" + key + " := " + std::to_string(description.first_parameter) + "'/>";
        return "<Script code='" + key + " := -k" + std::to_string(description.other_key) + "'/>";
      case LeafType::Constant: return description.first_parameter == 1 ? "<AlwaysSuccess/>" : "<AlwaysFailure/>";
      case LeafType::Sync: return "<Q id='" + std::to_string(description.id) + "' pattern='" + description.pattern + "'/>";
    }
  }

  if (description.kind == Kind::IfElse) {
    std::string xml = "<IfElse if='" + condition_xml(description.condition) + "'>";
    for (auto& child : description.children) xml += kodama_xml(child);
    return xml + "</IfElse>";
  }

  if (description.kind == Kind::Switch) {
    std::string xml = "<Switch2 variable='{" + key + "}' case_1='-1' case_2='1'>";
    for (auto& child : description.children) xml += kodama_xml(child);
    return xml + "</Switch2>";
  }

  if (description.kind == Kind::If || description.kind == Kind::While) {
    const std::string tag = kind_name(description.kind);
    const std::string otherwise = description.second_parameter == 1 ? "Success" : "Failure";
    const std::string loop_count = description.kind == Kind::While ? " loop_count='" + std::to_string(description.first_parameter) + "'" : "";
    return "<" + tag + " if='" + condition_xml(description.condition) + "'" + loop_count + " else='" + otherwise + "'>" + kodama_xml(description.children[0]) +
           "</" + tag + ">";
  }

  auto attribute = [](const char* name, int value) { return std::string(" ") + name + "='" + std::to_string(value) + "'"; };

  std::string attributes;
  switch (description.kind) {
    case Kind::Parallel:
      attributes = attribute("success_count", description.first_parameter) + attribute("failure_count", description.second_parameter);
      break;
    case Kind::ParallelAll: attributes = attribute("max_failures", description.first_parameter); break;
    case Kind::Repeat: attributes = attribute("cycles", description.first_parameter); break;
    case Kind::Retry: attributes = attribute("attempts", description.first_parameter); break;
    case Kind::Timeout:
    case Kind::Delay: attributes = attribute("milliseconds", description.first_parameter); break;
    default: break;
  }

  const std::string tag = kind_name(description.kind);
  std::string xml = "<" + tag + attributes + ">";
  for (auto& child : description.children) xml += kodama_xml(child);
  return xml + "</" + tag + ">";
}

static bool evaluate(const ConditionDescription& condition) {
  const int value = global_values[condition.key];
  const int other_value = global_values[condition.other_key];

  switch (condition.form) {
    case 0: return value > 0;
    case 1: return guard(value);
    case 2: return !guard(value);
    case 3: return guard(value) || other_value > 0;
    case 4: return other_value > 0 && guard(value);
    case 5: return true;
    case 6: return false;
    default: return guard(condition.literal);
  }
}

// 素朴な実装: ノードをポインタでつなぎ、毎 tick 根から辿る。
// Action（と Parallel）は strand ごとに 1 tick に1つだけ tick する。2つめは入っただけ（始めない）にして Running を返し、
// 次の tick に始める。Parallel の子はそれぞれ別の strand。
// 最適化すると、閾値が 1/1 で子が1つの Parallel は外れる。
struct ReferenceNode {
  const Description& description;
  std::vector<std::unique_ptr<ReferenceNode>> children;

  // 入っていて、まだ終わっていない
  bool active = false;

  // Action・Parallel: start 済み（入っただけで始めていなければ false）
  bool started = false;

  // Sequence 系: 再開する子, IfElse・Switch: 選んだ子
  size_t position = 0;

  // Repeat/Retry/While の回数, スクリプトのパターン位置
  int count = 0, step = 0;

  // Delay: 待っている / 子に入った, Delay・Timeout の期限
  bool waiting = false, child_entered = false;
  int deadline = 0;

  // Parallel: 子ごとの結果
  std::vector<Status> results;

  explicit ReferenceNode(const Description& description) : description(description) {
    for (auto& child : description.children) children.push_back(std::make_unique<ReferenceNode>(child));
    results.assign(children.size(), Status::Idle);
  }

  bool uses_action() const {
    if (is_parallel()) return !(optimized && removed_by_optimization());
    return description.kind == Kind::Action;
  }

  bool is_parallel() const { return description.kind == Kind::Parallel || description.kind == Kind::ParallelAll; }

  bool removed_by_optimization() const {
    if (children.size() != 1) return false;

    // 子が1つなら 0（既定）・1・-1 のどれも閾値 1 になる
    auto is_one = [](int value) { return value >= -1 && value <= 1; };
    if (description.kind == Kind::ParallelAll) return is_one(description.first_parameter);
    return is_one(description.first_parameter) && is_one(description.second_parameter);
  }

  void halt() {
    if (!active) return;

    for (auto& child : children) child->halt();
    if (description.kind == Kind::Action && description.leaf == LeafType::Scripted && started) {
      *log_output += "h" + std::to_string(description.id) + " ";
      step = 0;
    }

    started = false;
    position = 0;
    waiting = false;
    child_entered = false;
    results.assign(children.size(), Status::Idle);
    active = false;
  }

  Status tick(bool& action_used) {
    const bool entering = !active;
    active = true;

    Status result;
    if (uses_action()) {
      if (!started) {
        if (action_used) return Status::Running;

        started = true;
        if (description.leaf == LeafType::Scripted && description.kind == Kind::Action) {
          *log_output += "s" + std::to_string(description.id) + " ";
        }
      }

      action_used = true;
      result = is_parallel() ? parallel() : act();
      if (result != Status::Running) started = false;
    } else if (is_parallel()) {
      result = children[0]->tick(action_used);
    } else {
      result = run(entering, action_used);
    }

    if (result != Status::Running) active = false;
    return result;
  }

  Status act() {
    if (description.leaf == LeafType::Constant) return description.first_parameter == 1 ? Status::Success : Status::Failure;

    if (description.kind == Kind::Action) {
      if (description.leaf == LeafType::Scripted) return scripted(description.pattern, description.id, step);

      global_values[description.key] = (++writer_value % 3) - 1;
      return Status::Success;
    }

    return Status::Idle;
  }

  Status parallel() {

    const bool wait_for_all = description.kind == Kind::ParallelAll;
    const int total = (int)children.size();
    auto threshold = [total](int value, int default_value) { return value > 0 ? value : value < 0 ? total + value + 1 : default_value; };

    const int success_threshold = wait_for_all ? total : threshold(description.first_parameter, total);
    int failure_threshold = wait_for_all ? threshold(description.first_parameter, 1) : threshold(description.second_parameter, 1);

    // 失敗数が「子の数 - 成功のしきい値」を超えたら、成功には届かないので Failure（BT.CPP と同じ）
    if (!wait_for_all) failure_threshold = std::min(failure_threshold, total - success_threshold + 1);

    int successes = 0, failures = 0;
    for (size_t child = 0; child < children.size(); child++) {
      if (results[child] == Status::Idle || results[child] == Status::Running) {
        bool child_action_used = false;
        results[child] = children[child]->tick(child_action_used);
      }

      if (results[child] == Status::Success) successes++;
      else if (results[child] == Status::Failure) failures++;

      // BT.CPP と同じく残りの子は tick しない
      if (!wait_for_all && (successes >= success_threshold || failures >= failure_threshold)) break;
    }

    Status out;
    if (wait_for_all) {
      if (successes + failures < total) return Status::Running;
      out = failures >= failure_threshold ? Status::Failure : Status::Success;
    } else {
      if (successes < success_threshold && failures < failure_threshold) return Status::Running;
      out = successes >= success_threshold ? Status::Success : Status::Failure;
    }

    for (auto& child : children) child->halt();
    results.assign(children.size(), Status::Idle);
    return out;
  }

  Status run(bool entering, bool& action_used) {
    const Status otherwise = description.second_parameter == 1 ? Status::Success : Status::Failure;

    switch (description.kind) {
      case Kind::Script:
        if (description.leaf == LeafType::Constant) return description.first_parameter == 1 ? Status::Success : Status::Failure;
        if (description.leaf == LeafType::Sync) return scripted(description.pattern, description.id, step);

        global_values[description.key] = description.form == 0 ? description.first_parameter : -global_values[description.other_key];
        return Status::Success;

      case Kind::Sequence:
      case Kind::SequenceWithMemory:
      case Kind::Fallback: {
        const Status continue_status = description.kind == Kind::Fallback ? Status::Failure : Status::Success;
        const Status stop = continue_status == Status::Success ? Status::Failure : Status::Success;

        for (;;) {
          Status status = children[position]->tick(action_used);
          if (status == Status::Running) return status;

          if (status == stop) {
            if (description.kind != Kind::SequenceWithMemory) position = 0;
            return status;
          }

          if (++position < children.size()) continue;

          position = 0;
          return continue_status;
        }
      }

      case Kind::Inverter: {
        Status status = children[0]->tick(action_used);
        return status == Status::Running ? status : status == Status::Success ? Status::Failure : Status::Success;
      }

      case Kind::ForceSuccess: {
        Status status = children[0]->tick(action_used);
        return status == Status::Running ? status : Status::Success;
      }

      case Kind::ForceFailure: {
        Status status = children[0]->tick(action_used);
        return status == Status::Running ? status : Status::Failure;
      }

      case Kind::KeepRunningUntilFailure: {
        Status status = children[0]->tick(action_used);
        return status == Status::Success ? Status::Running : status;
      }

      case Kind::Repeat:
      case Kind::Retry: {
        const bool is_repeat = description.kind == Kind::Repeat;
        if (entering) count = 0;

        for (;;) {
          Status status = children[0]->tick(action_used);
          if (status == Status::Running) return status;
          if (is_repeat ? status == Status::Failure : status == Status::Success) return status;
          if (++count >= description.first_parameter) return is_repeat ? Status::Success : Status::Failure;
        }
      }

      case Kind::Delay: {
        if (!child_entered) {
          if (!waiting) {
            deadline = virtual_milliseconds + description.first_parameter;
            waiting = true;
          }
          if (virtual_milliseconds < deadline) return Status::Running;

          waiting = false;
          child_entered = true;
        }

        Status status = children[0]->tick(action_used);
        if (status != Status::Running) child_entered = false;
        return status;
      }

      // 期限は入ったときから数え、実行中は子より先に調べる
      case Kind::Timeout:
        if (entering) {
          deadline = virtual_milliseconds + description.first_parameter;
          if (virtual_milliseconds >= deadline) return Status::Failure;
        } else if (virtual_milliseconds >= deadline) {
          children[0]->halt();
          return Status::Failure;
        }
        return children[0]->tick(action_used);

      // 子に入るときだけ評価する
      case Kind::If:
        if (entering && !evaluate(description.condition)) return otherwise;
        return children[0]->tick(action_used);

      // 子が実行中の間も、子より先に毎 tick 評価する。子が Success なら、条件が真のうちは loop_count 回まで入り直す
      case Kind::While: {
        if (entering) count = 0;
        if (!evaluate(description.condition)) {
          children[0]->halt();
          return otherwise;
        }

        for (;;) {
          Status status = children[0]->tick(action_used);
          if (status != Status::Success) return status;
          if (description.first_parameter >= 0 && ++count >= description.first_parameter) return Status::Success;
          if (!evaluate(description.condition)) return otherwise;
        }
      }

      case Kind::IfElse:
        if (entering) position = evaluate(description.condition) ? 0 : 1;
        return children[position]->tick(action_used);

      case Kind::Switch:
        if (entering) {
          const int value = global_values[description.key];
          position = value == -1 ? 0 : value == 1 ? 1 : 2;
        }
        return children[position]->tick(action_used);

      default:
        std::printf("reference: unexpected kind %s\n", kind_name(description.kind));
        std::exit(2);
    }
  }

  void flatten(std::vector<ReferenceNode*>& out) {
    out.push_back(this);
    for (auto& child : children) child->flatten(out);
  }
};

struct Scenario {
  int ticks;

  // tick ごとに (key, val) または (-1, 0)
  std::vector<std::pair<int, int>> writes;

  int halt_at;
};

static Scenario make_scenario(uint32_t seed, int ticks) {
  std::mt19937 random_engine(seed * 7 + 1);
  Scenario scenario{ticks, {}, -1};

  for (int index = 0; index < ticks; index++) {
    if (random_engine() % 3 == 0) scenario.writes.push_back({(int)(random_engine() % 4), (int)(random_engine() % 3) - 1});
    else scenario.writes.push_back({-1, 0});
  }

  if (random_engine() % 2) scenario.halt_at = ticks / 2;

  return scenario;
}

static std::string status_letter(Status status) {
  switch (status) {
    case Status::Idle: return "I";
    case Status::Running: return "R";
    case Status::Success: return "S";
    case Status::Failure: return "F";
  }
  return "?";
}

static Clock::time_point virtual_now(void*) { return Clock::time_point{} + std::chrono::milliseconds(virtual_milliseconds); }

static std::string run_kodama(const Description& description, const Scenario& scenario, bool optimization) {
  std::string log;
  log_output = &log;
  writer_value = 0;
  virtual_milliseconds = 0;

  TreeBuilder builder;
  builder.set_optimization(optimization);
  builder.register_node<KodamaScripted>("L");
  builder.register_node<KodamaWriter>("W");
  builder.register_node<KodamaSync>("Q");
  builder.register_condition<KodamaGuard>("G");

  auto blackboard = std::make_shared<Blackboard>();
  for (int index = 0; index < 4; index++) blackboard->set("k" + std::to_string(index), 1);

  std::string variables;
  for (int index = 0; index < 4; index++) variables += "<Variable name='k" + std::to_string(index) + "' type='int'/>";

  const std::string xml = "<Kodama><Tree id='T'>" + variables + kodama_xml(description) + "</Tree></Kodama>";
  std::unique_ptr<Tree> tree_pointer;
  try {
    tree_pointer = builder.build({{xml}}, "T", blackboard);
  } catch (const Error& error) {
    return std::string("build failed: ") + error.what() + "\n  " + xml + "\n";
  }
  Tree& tree = *tree_pointer;
  tree.set_clock(virtual_now, nullptr);

  for (int index = 0; index < scenario.ticks; index++) {
    if (scenario.writes[index].first >= 0) {
      blackboard->set("k" + std::to_string(scenario.writes[index].first), scenario.writes[index].second);
    }

    // 参照実装は終わると最初からやり直すので、合わせる
    if (tree.running_path().empty()) tree.initialize();
    Status status = tree.tick();
    log += "|" + status_letter(status);

    if (!optimization) {
      log += " path";
      for (uint32_t node : tree.running_path()) log += " " + std::to_string(node);
    }
    log += "\n";

    if (index == scenario.halt_at) {
      tree.halt();
      log += "HALT\n";
    }

    virtual_milliseconds++;
  }

  return log;
}

static std::string run_reference(const Description& description, const Scenario& scenario, bool optimization) {
  optimized = optimization;
  std::string log;
  log_output = &log;
  writer_value = 0;
  virtual_milliseconds = 0;

  for (int index = 0; index < 4; index++) global_values[index] = 1;
  ReferenceNode root(description);

  std::vector<ReferenceNode*> nodes;
  root.flatten(nodes);

  for (int index = 0; index < scenario.ticks; index++) {
    if (scenario.writes[index].first >= 0) global_values[scenario.writes[index].first] = scenario.writes[index].second;

    bool action_used = false;
    Status status = root.tick(action_used);
    log += "|" + status_letter(status);

    if (!optimization) {
      // メインの strand: 根から実行中の子を辿り、Parallel で止まる
      log += " path";
      ReferenceNode* node = root.active ? &root : nullptr;
      while (node) {
        size_t position = 0;
        while (nodes[position] != node) position++;
        log += " " + std::to_string(position);

        if (node->uses_action()) break;
        ReferenceNode* next = nullptr;
        for (auto& child : node->children)
          if (child->active) next = child.get();
        node = next;
      }
    }
    log += "\n";

    if (index == scenario.halt_at) {
      root.halt();
      log += "HALT\n";
    }

    virtual_milliseconds++;
  }

  return log;
}

int main(int argument_count, char** arguments) {
  int iterations = argument_count > 1 ? std::atoi(arguments[1]) : 3000;
  int bad = 0;

  for (int seed = 1; seed <= iterations; seed++) {
    RandomTree generator((uint32_t)seed);
    Description description = generator.build(6);
    Scenario scenario = make_scenario((uint32_t)seed, 60);

    for (bool optimization : {false, true}) {
      const std::string expected = run_reference(description, scenario, optimization);
      const std::string actual = run_kodama(description, scenario, optimization);
      if (actual == expected) continue;

      if (bad < 3) {
        size_t index = 0, line = 0, line_start = 0;
        while (index < actual.size() && index < expected.size() && actual[index] == expected[index]) {
          if (actual[index] == '\n') {
            line++;
            line_start = index + 1;
          }
          index++;
        }

        std::string reference_line = expected.substr(line_start, expected.find('\n', line_start) - line_start);
        std::string kodama_line = actual.substr(line_start, actual.find('\n', line_start) - line_start);
        std::printf(
            "seed %d (optimization %s) differs at line %zu\n  tree     : %s\n  reference: %s\n  kodama   : %s\n",
            seed,
            optimization ? "on" : "off",
            line,
            kodama_xml(description).c_str(),
            reference_line.c_str(),
            kodama_line.c_str());
      }

      bad++;
    }
  }

  std::printf("%d/%d runs identical to the reference\n", 2 * iterations - bad, 2 * iterations);
  return bad != 0;
}
