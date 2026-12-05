// 独立した素朴な参照実装との差分テスト。ランダムなツリー・リーフの振る舞い・
// ブラックボードの変更に対し、kodama が参照実装とまったく同じイベントログ
// （リーフの tick / halt と各 tick の根のステータス）を出すことを確認する。
// 最適化した木と、定義ファイルどおりの木の両方を確かめる。
#include <kodama/kodama.hpp>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace kodama;

struct Description {
  Kind kind;
  int first_parameter = 0, second_parameter = 0;

  // 0 スクリプト, 1 ガード, 2 書き込み, 3 定数（first_parameter が 1 なら Success）
  int leaf = 0;

  // ガードと定数の書き方（kodama_xml を参照）。参照実装には関係しない
  int form = 0;

  // Precondition・IfElse: 0 キーのガード, 1 真の定数, 2 偽の定数。Precondition は second_parameter が 1 なら else="Success"

  // スクリプトの id とパターン
  int id = 0;
  std::string pattern;

  // ガード / 書き込みのブラックボードキー
  int key = 0;

  std::vector<Description> children;
};

struct RandomTree {
  std::mt19937 random_engine;
  int leaf_id = 0;

  explicit RandomTree(uint32_t seed) : random_engine(seed) {}

  int random_below(int limit) { return (int)(random_engine() % (uint32_t)limit); }

  Description build(int depth) {
    Description description;
    int choice = depth <= 0 ? 0 : random_below(16);

    if (choice < 5) {
      description.kind = Kind::Leaf;
      int kind_choice = random_below(10);
      static const char* patterns[] = { "S", "F", "RS", "RRS", "RF", "R", "SRF", "RRRRS", "FS" };

      if (kind_choice < 5) {
        description.leaf = 0;
        description.id = leaf_id++;
        description.pattern = patterns[random_below(9)];
      } else if (kind_choice < 8) {
        description.leaf = 1;
        description.key = random_below(4);
        description.form = random_below(2);
      } else if (kind_choice < 9) {
        description.leaf = 2;
        description.key = random_below(4);
      } else {
        description.leaf = 3;
        description.first_parameter = random_below(2);
        description.form = random_below(3);
      }

      return description;
    }

    static const Kind controls[] = {
        Kind::Sequence,
        Kind::SequenceWithMemory,
        Kind::Fallback,
        Kind::ReactiveSequence,
        Kind::ReactiveFallback,
        Kind::Parallel,
        Kind::ParallelAll,
        Kind::IfElse,
    };
    static const Kind decorators[] = {
        Kind::Inverter,
        Kind::ForceSuccess,
        Kind::ForceFailure,
        Kind::Repeat,
        Kind::Retry,
        Kind::KeepRunningUntilFailure,
        Kind::Timeout,
        Kind::Precondition,
        Kind::Delay,
    };

    if (choice < 12) {
      description.kind = controls[random_below(8)];

      if (description.kind == Kind::Parallel) {
        description.first_parameter = random_below(3) - 1;
        description.second_parameter = random_below(3);
      }
      if (description.kind == Kind::ParallelAll) description.first_parameter = random_below(3) - 1;

      int child_total = 1 + random_below(4);
      // しきい値は子の数まで（超えると構築時エラー）
      if (description.kind == Kind::Parallel && description.second_parameter > child_total) description.second_parameter = child_total;
      if (description.kind == Kind::IfElse) {
        description.first_parameter = random_below(3);
        description.key = random_below(4);
        child_total = 2;
      }

      for (int index = 0; index < child_total; index++) description.children.push_back(build(depth - 1));
    } else {
      description.kind = decorators[random_below(9)];

      if (description.kind == Kind::Repeat || description.kind == Kind::Retry) description.first_parameter = 1 + random_below(3);

      if (description.kind == Kind::Precondition) {
        description.first_parameter = random_below(3);
        description.second_parameter = random_below(2);
        description.key = random_below(4);
      }

      // 発火させず、実行を決定的に保つ
      if (description.kind == Kind::Timeout) description.first_parameter = 1000000;

      description.children.push_back(build(depth - 1));
    }

    return description;
  }
};

static std::string* log_output = nullptr;
static int global_values[4];  // 参照実装のブラックボード
static int writer_value = 0;

static Status scripted(const std::string& pattern, int id, int& step) {
  char character = pattern[step++ % pattern.size()];
  *log_output += "t" + std::to_string(id) + character + " ";

  return character == 'S' ? Status::Success : character == 'F' ? Status::Failure : Status::Running;
}

struct KodamaScripted : Leaf {
  In<int> id{this, "id"};
  In<std::string> pattern{this, "pattern"};
  int step = 0;

  Status tick(Context&) override { return scripted(*pattern, *id, step); }

  void halt() override {
    *log_output += "h" + std::to_string(*id) + " ";
    step = 0;
  }
};

struct KodamaGuard : Leaf {
  In<int> value{this, "x"};

  KodamaGuard() { pure = true; }

  Status tick(Context&) override { return *value > 0 ? Status::Success : Status::Failure; }
};

struct KodamaWriter : Leaf {
  Out<int> out{this, "out"};

  Status tick(Context&) override {
    out.set((++writer_value % 3) - 1);
    return Status::Success;
  }
};

static std::string kodama_xml(const Description& description) {
  const std::string key = "k" + std::to_string(description.key);

  if (description.kind == Kind::Leaf) {
    if (description.leaf == 0) return "<L id='" + std::to_string(description.id) + "' pattern='" + description.pattern + "'/>";
    if (description.leaf == 1) return description.form == 0 ? "<G x='{" + key + "}'/>" : "<Condition if='" + key + " &gt; 0'/>";
    if (description.leaf == 2) return "<W out='{" + key + "}'/>";

    const bool success = description.first_parameter == 1;
    if (description.form == 0) return success ? "<AlwaysSuccess/>" : "<AlwaysFailure/>";
    if (description.form == 1) return success ? "<Condition if='true'/>" : "<Condition if='false'/>";
    return success ? "<Condition if='2 * 3 == 6'/>" : "<Condition if='!(1 &lt; 2)'/>";
  }

  static const char* conditions[] = {"", "true", "1 &gt; 2"};

  if (description.kind == Kind::IfElse) {
    const std::string condition = description.first_parameter == 0 ? key + " &gt; 0" : conditions[description.first_parameter];
    std::string xml = "<IfElse if='" + condition + "'>";
    for (auto& child : description.children) xml += kodama_xml(child);
    return xml + "</IfElse>";
  }

  if (description.kind == Kind::Precondition) {
    const std::string condition = description.first_parameter == 0 ? key + " &gt; 0" : conditions[description.first_parameter];
    const std::string otherwise = description.second_parameter == 1 ? "Success" : "Failure";
    return "<Precondition if='" + condition + "' else='" + otherwise + "'>" + kodama_xml(description.children[0]) + "</Precondition>";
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

// 教科書的な実装: ノードをポインタでつなぎ、毎 tick 根から辿る。
struct ReferenceNode {
  Kind kind;
  int first_parameter = 0, second_parameter = 0, leaf = 0, id = 0, key = 0;
  std::string pattern;
  std::vector<std::unique_ptr<ReferenceNode>> children;
  Status status = Status::Idle;

  // Sequence/Fallback: 再開する子, Reactive: 実行中の子 + 1 (0 = なし)
  size_t index = 0;

  // Repeat/Retry の回数, スクリプトのパターン位置
  int count = 0, step = 0;

  // Parallel: 0 実行中 / 未開始, 1 成功, 2 失敗
  std::vector<int> done;

  static Status continue_status_of(Kind kind) {
    return (kind == Kind::Fallback || kind == Kind::ReactiveFallback) ? Status::Failure : Status::Success;
  }

  static Status stop_of(Kind kind) { return continue_status_of(kind) == Status::Success ? Status::Failure : Status::Success; }

  // 実際に halt するのは実行中のノードだけ。終了した SequenceWithMemory は、次回そこから
  // 再開するため失敗した子のインデックスを保持する。
  void halt() {
    if (status == Status::Running) {
      if (kind == Kind::Leaf) {
        if (leaf == 0) {
          *log_output += "h" + std::to_string(id) + " ";
          step = 0;
        }
      } else {
        for (auto& child : children) child->halt();
      }

      index = 0;
    }

    if (kind == Kind::Parallel || kind == Kind::ParallelAll) done.assign(children.size(), 0);
    status = Status::Idle;
  }

  Status tick() {
    bool fresh = status != Status::Running;
    status = run(fresh);
    return status;
  }

  Status run(bool fresh) {
    switch (kind) {
      case Kind::Leaf:
        if (leaf == 0) return scripted(pattern, id, step);
        if (leaf == 1) return global_values[key] > 0 ? Status::Success : Status::Failure;
        if (leaf == 3) return first_parameter == 1 ? Status::Success : Status::Failure;

        global_values[key] = (++writer_value % 3) - 1;
        return Status::Success;

      case Kind::Sequence:
      case Kind::SequenceWithMemory:
      case Kind::Fallback: {
        Status continue_status = continue_status_of(kind), stop = stop_of(kind);

        for (size_t child = index; child < children.size(); child++) {
          Status status = children[child]->tick();

          if (status == Status::Running) {
            index = child;
            return status;
          }

          if (status == stop) {
            index = kind == Kind::SequenceWithMemory ? child : 0;
            return status;
          }
        }

        index = 0;
        return continue_status;
      }

      case Kind::ReactiveSequence:
      case Kind::ReactiveFallback: {
        Status continue_status = continue_status_of(kind), stop = stop_of(kind);
        if (fresh) index = 0;

        for (size_t child = 0; child < children.size(); child++) {
          Status status = children[child]->tick();

          if (status == Status::Running) {
            if (index && index - 1 != child) children[index - 1]->halt();
            index = child + 1;
            return status;
          }

          if (index == child + 1) index = 0;  // 実行中の子が終了した

          if (status == stop) {
            if (index) {
              children[index - 1]->halt();
              index = 0;
            }
            return status;
          }
        }

        return continue_status;
      }

      case Kind::Parallel: {
        int total = (int)children.size(), successes = 0, failures = 0;
        if (fresh) done.assign(children.size(), 0);

        int success_threshold = first_parameter > 0 ? first_parameter : (first_parameter < 0 ? total + first_parameter + 1 : total);
        int failure_threshold = second_parameter > 0 ? second_parameter : (second_parameter < 0 ? total + second_parameter + 1 : 1);
        // 失敗数が「子の数 - 成功のしきい値」を超えたら、成功には届かないので Failure（BT.CPP と同じ）
        failure_threshold = std::min(failure_threshold, total - success_threshold + 1);

        for (size_t child = 0; child < children.size(); child++) {
          if (!done[child]) {
            Status status = children[child]->tick();
            if (status != Status::Running) done[child] = status == Status::Success ? 1 : 2;
          }

          if (done[child] == 1) successes++;
          else if (done[child] == 2) failures++;

          // BT.CPP と同じく残りの子は tick しない
          if (successes >= success_threshold || failures >= failure_threshold) break;
        }

        if (successes >= success_threshold || failures >= failure_threshold) {
          for (auto& child : children) child->halt();
          return successes >= success_threshold ? Status::Success : Status::Failure;
        }

        return Status::Running;
      }

      case Kind::ParallelAll: {
        int total = (int)children.size(), successes = 0, failures = 0;
        if (fresh) done.assign(children.size(), 0);

        int failure_threshold = first_parameter > 0 ? first_parameter : (first_parameter < 0 ? total + first_parameter + 1 : 1);

        for (size_t child = 0; child < children.size(); child++) {
          if (!done[child]) {
            Status status = children[child]->tick();
            if (status != Status::Running) done[child] = status == Status::Success ? 1 : 2;
          }

          if (done[child] == 1) successes++;
          else if (done[child] == 2) failures++;
        }

        if (successes + failures < total) return Status::Running;
        return failures >= failure_threshold ? Status::Failure : Status::Success;
      }

      case Kind::Inverter: {
        Status status = children[0]->tick();
        return status == Status::Running ? status : status == Status::Success ? Status::Failure : Status::Success;
      }

      case Kind::ForceSuccess: {
        Status status = children[0]->tick();
        return status == Status::Running ? status : Status::Success;
      }

      case Kind::ForceFailure: {
        Status status = children[0]->tick();
        return status == Status::Running ? status : Status::Failure;
      }

      case Kind::KeepRunningUntilFailure: {
        Status status = children[0]->tick();
        return status == Status::Success ? Status::Running : status;
      }

      case Kind::Repeat:
      case Kind::Retry: {
        bool is_repeat = kind == Kind::Repeat;
        if (fresh) count = 0;

        for (;;) {
          Status status = children[0]->tick();
          if (status == Status::Running) return status;
          if (is_repeat ? status == Status::Failure : status == Status::Success) return status;
          if (first_parameter >= 0 && ++count >= first_parameter) return is_repeat ? Status::Success : Status::Failure;
        }
      }

      // このテストでは発火しない。Delay は待ち時間 0
      case Kind::Timeout:
      case Kind::Delay:
        return children[0]->tick();

      // 子を始めるときだけ条件を評価する
      case Kind::Precondition: {
        const bool condition = first_parameter == 0 ? global_values[key] > 0 : first_parameter == 1;
        if (fresh && !condition) return second_parameter == 1 ? Status::Success : Status::Failure;
        return children[0]->tick();
      }

      // 子を始めるときだけ条件を評価し、選んだ子を終わるまで続ける
      case Kind::IfElse: {
        if (fresh) index = (first_parameter == 0 ? global_values[key] > 0 : first_parameter == 1) ? 0 : 1;
        return children[index]->tick();
      }

      default:
        return Status::Failure;
    }
  }
};

static std::unique_ptr<ReferenceNode> build_reference(const Description& description) {
  auto node = std::make_unique<ReferenceNode>();
  node->kind = description.kind;
  node->first_parameter = description.first_parameter;
  node->second_parameter = description.second_parameter;
  node->leaf = description.leaf;
  node->id = description.id;
  node->key = description.key;
  node->pattern = description.pattern;

  for (auto& child : description.children) node->children.push_back(build_reference(child));

  return node;
}

struct Script {
  int ticks;

  // tick ごとに (key, val) または (-1, 0)
  std::vector<std::pair<int, int>> writes;

  int halt_at;
};

static Script make_script(uint32_t seed, int ticks) {
  std::mt19937 random_engine(seed * 7 + 1);
  Script script{ ticks, {}, -1 };

  for (int index = 0; index < ticks; index++) {
    if (random_engine() % 3 == 0) script.writes.push_back({ (int)(random_engine() % 4), (int)(random_engine() % 3) - 1 });
    else script.writes.push_back({ -1, 0 });
  }

  if (random_engine() % 2) script.halt_at = ticks / 2;

  return script;
}

static std::string run_kodama(const Description& description, const Script& script, bool optimization) {
  std::string log;
  log_output = &log;
  writer_value = 0;

  TreeBuilder builder;
  builder.set_optimization(optimization);
  builder.register_node<KodamaScripted>("L");
  builder.register_node<KodamaGuard>("G");
  builder.register_node<KodamaWriter>("W");

  auto blackboard = std::make_shared<Blackboard>();
  for (int index = 0; index < 4; index++) blackboard->set("k" + std::to_string(index), 1);

  std::string variables;
  for (int index = 0; index < 4; index++) variables += "<Variable name='k" + std::to_string(index) + "' type='int'/>";

  auto tree_pointer =
      builder.build("<Kodama><Tree id='T'>" + variables + kodama_xml(description) + "</Tree></Kodama>", "T", blackboard);
  Tree& tree = *tree_pointer;

  for (int index = 0; index < script.ticks; index++) {
    if (script.writes[index].first >= 0) {
      blackboard->set("k" + std::to_string(script.writes[index].first), script.writes[index].second);
    }

    Status status = tree.tick();
    log += "|" + std::to_string((int)status) + "\n";

    if (index == script.halt_at) {
      tree.halt();
      log += "HALT\n";
    }
  }

  return log;
}

static std::string run_reference(const Description& description, const Script& script) {
  std::string log;
  log_output = &log;
  writer_value = 0;

  for (int index = 0; index < 4; index++) global_values[index] = 1;
  auto root = build_reference(description);

  for (int index = 0; index < script.ticks; index++) {
    if (script.writes[index].first >= 0) global_values[script.writes[index].first] = script.writes[index].second;

    Status status = root->tick();
    log += "|" + std::to_string((int)status) + "\n";

    if (index == script.halt_at) {
      root->halt();
      log += "HALT\n";
    }
  }

  return log;
}

int main(int argument_count, char** arguments) {
  int iterations = argument_count > 1 ? std::atoi(arguments[1]) : 3000;
  int bad = 0;

  for (int seed = 1; seed <= iterations; seed++) {
    RandomTree generator((uint32_t)seed);
    Description description = generator.build(6);
    Script script = make_script((uint32_t)seed, 60);

    const std::string expected = run_reference(description, script);

    for (bool optimization : {false, true}) {
      const std::string actual = run_kodama(description, script, optimization);
      if (actual == expected) continue;

      if (bad < 3) {
        size_t index = 0, line = 0, tick_start = 0;
        while (index < actual.size() && index < expected.size() && actual[index] == expected[index]) {
          if (actual[index] == '\n') {
            line++;
            tick_start = index + 1;
          }
          index++;
        }

        std::string reference_line = expected.substr(tick_start, expected.find('\n', tick_start) - tick_start);
        std::string kodama_line = actual.substr(tick_start, actual.find('\n', tick_start) - tick_start);
        std::printf(
            "seed %d (optimization %s) differs at tick %zu\n  reference: %s\n  kodama   : %s\n",
            seed,
            optimization ? "on" : "off",
            line,
            reference_line.c_str(),
            kodama_line.c_str());
      }

      bad++;
    }
  }

  std::printf("%d/%d runs identical to the reference\n", 2 * iterations - bad, 2 * iterations);
  return bad != 0;
}
