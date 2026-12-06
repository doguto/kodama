#include <string>
#include <thread>

#include "helpers.hpp"

using namespace test;

struct Retrigger;
static Retrigger* retrigger_instance = nullptr;

// 条件が成り立ち、しかもトリガーが新しく来たら子を最初からやり直す
struct Retrigger : Decorator {
  In<bool> condition{this, "if"};
  In<int64_t> trigger{this, "trigger"};
  int64_t seen = 0;
  int ticks = 0, halts = 0;

  Retrigger() { retrigger_instance = this; }

  Status tick(Context&, Child& child) override {
    ticks++;

    if (*trigger != seen) {
      seen = *trigger;
      if (child.running()) child.halt();
    }

    if (!*condition && !child.running()) return Status::Failure;
    return child.tick();
  }

  void halt() override { halts++; }
};

// 子の結果を数えて、n 回成功したら Success
struct CountSuccess : Decorator {
  In<int> threshold{this, "n"};
  int got = 0;

  void start(Context&) override { got = 0; }

  Status tick(Context&, Child& child) override {
    Status status = child.tick();
    if (status == Status::Success && ++got >= *threshold) return Status::Success;
    if (status == Status::Failure) return Status::Failure;
    return Status::Running;
  }
};

struct Counter {
  int made = 0;
  int64_t total = 0;
};

// デフォルト構築できず、登録時の引数を受け取る Action
struct AddTo : Action {
  AddTo(Counter& counter, Status result) : counter(counter), result(result) { counter.made++; }

  Counter& counter;
  Status result;
  In<int64_t> step{this, "step", int64_t{1}};

  Status tick(Context&) override {
    counter.total += *step;
    return result;
  }
};

int main() {
  // 独自デコレータ: 子の続きから再開・やり直し・halt
  {
    Fixture fixture;
    fixture.builder.register_node<Retrigger>("Retrigger");

    auto blackboard = std::make_shared<Blackboard>();
    auto tree_pointer = fixture.build(
        "<Sequence><Retrigger if='{go}' trigger='{trig}'><Sequence><S/><S/></Sequence></Retrigger><S/></Sequence>",
        blackboard,
        "<Variable name='go' type='bool' initial_value='true'/><Variable name='trig' type='int' initial_value='0'/>");
    Tree& tree = *tree_pointer;
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };

    // 子の strand でも Action は 1 tick に1つ。2つめの S は次の tick に始まる
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 0);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 2);  // 子は続きから
    CHECK(retrigger_instance->ticks == 3);                                    // デコレータは毎 tick 呼ばれる

    tree.post([](Blackboard& blackboard) { blackboard.set<int64_t>("trig", 1); });
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[1]->halts == 1 && fixture.scripts[0]->ticks == 2);  // 止めて最初から

    // まだ始まっていない Action は、止めても halt() されない
    tree.halt();
    CHECK(retrigger_instance->halts == 1 && fixture.scripts[1]->halts == 1);

    // 親が止めるとデコレータと子も止まる
    tree.initialize();
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    tree.halt();
    CHECK(retrigger_instance->halts == 2 && fixture.scripts[1]->halts == 2);

    // 子が終わればデコレータも終わり、次の tick に次の Action へ進む
    fixture.scripts[1]->behavior = [] { return Status::Success; };
    fixture.scripts[2]->behavior = [] { return Status::Running; };
    tree.initialize();
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[2]->ticks == 0);
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[2]->ticks == 1);

    // 条件が偽で子が動いていなければ Failure
    tree.halt();
    tree.post([](Blackboard& blackboard) { blackboard.set<bool>("go", false); });
    tree.initialize();
    CHECK(tree.tick() == Status::Failure);
  }

  // デコレータが終わると、実行中の子は自動で止まる
  {
    Fixture fixture;
    fixture.builder.register_node<CountSuccess>("CountSuccess");
    auto tree_pointer = fixture.build("<CountSuccess n='2'><Sequence><AlwaysSuccess/><S/></Sequence></CountSuccess>");
    Tree& tree = *tree_pointer;

    int count = 0;
    fixture.scripts[0]->behavior = [&] { return ++count % 2 ? Status::Running : Status::Success; };

    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Success);

    // 入り直すと start で数え直す
    tree.initialize();
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Success);
  }

  // Action とデコレータの取り違え
  {
    Fixture fixture;
    fixture.builder.register_node<CountSuccess>("CountSuccess");

    CHECK(has(error_of([&] { fixture.build("<CountSuccess n='1'/>"); }), "t.xml:1:22: 'CountSuccess' is a decorator and needs exactly one child"));
    CHECK(has(error_of([&] { fixture.build("<S><S/></S>"); }), "'S' is an action and cannot have a child"));
    CHECK(has(error_of([&] { fixture.build("<CountSuccess><S/><S/></CountSuccess>"); }), "must have exactly one child"));
    CHECK(has(error_of([&] { fixture.build("<CountSuccess><S/></CountSuccess>"); }), "<CountSuccess> requires port 'n'"));
  }

  // 登録時の引数: すべてのインスタンスに渡り、std::ref なら同じオブジェクトを共有する
  {
    Counter counter;
    Fixture fixture;
    fixture.builder.register_node<AddTo>("AddTo", std::ref(counter), Status::Success);
    CHECK(counter.made == 1);  // ポートを読むための1回

    auto tree_pointer = fixture.build("<Sequence><AddTo/><AddTo step='10'/></Sequence>");
    CHECK(counter.made == 3);
    CHECK(tree_pointer->tick() == Status::Running);
    CHECK(tree_pointer->tick() == Status::Success);
    CHECK(counter.total == 11);
  }

  // Parallel: 失敗数が「子の数 - 成功のしきい値」を超えたら、成功に届かないので Failure（Running のまま止まらない）
  {
    Fixture fixture;
    auto tree_pointer = fixture.build("<Parallel success_count='2' failure_count='2'><S/><S/></Parallel>");
    Tree& tree = *tree_pointer;
    int first_ticks = 0;
    fixture.scripts[0]->behavior = [&] { return ++first_ticks < 2 ? Status::Running : Status::Failure; };

    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Failure);
    CHECK(fixture.scripts[1]->ticks == 1);

    // 先に失敗が決まったら、残りの子は tick しない
    Fixture other_fixture;
    auto other_tree = other_fixture.build("<Parallel success_count='-1' failure_count='2'><S/><S/><S/></Parallel>");
    other_fixture.scripts[0]->behavior = [] { return Status::Failure; };
    CHECK(other_tree->tick() == Status::Failure);
    CHECK(other_fixture.scripts[1]->ticks == 0 && other_fixture.scripts[2]->ticks == 0);
  }

  // Parallel・ParallelAll のしきい値は 1 から子の数まで。範囲の外は構築時エラー
  {
    Fixture fixture;
    auto error_of_body = [&](const std::string& body) { return error_of([&] { fixture.build(body); }); };

    CHECK(has(error_of_body("<Parallel success_count='3'><S/><S/></Parallel>"), "<Parallel> thresholds must be between 1 and the number of children (2)"));
    CHECK(has(error_of_body("<Parallel failure_count='3'><S/><S/></Parallel>"), "<Parallel> thresholds must be between 1"));
    CHECK(has(error_of_body("<Parallel success_count='-3'><S/><S/></Parallel>"), "<Parallel> thresholds must be between 1"));
    CHECK(has(error_of_body("<ParallelAll max_failures='3'><S/><S/></ParallelAll>"), "<ParallelAll> thresholds must be between 1"));
    CHECK(error_of_body("<Parallel success_count='2' failure_count='2'><S/><S/></Parallel>").empty());
    CHECK(error_of_body("<Parallel success_count='-1' failure_count='-1'><S/><S/></Parallel>").empty());
  }

  // ParallelAll: 全部の子の終了を待ち、失敗が上限以上なら Failure
  {
    Fixture fixture;
    auto tree_pointer = fixture.build("<ParallelAll max_failures='2'><S/><S/><S/></ParallelAll>");
    Tree& tree = *tree_pointer;
    fixture.scripts[0]->behavior = [] { return Status::Failure; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };
    fixture.scripts[2]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Running);

    fixture.scripts[1]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Success);  // 失敗 1 < 2
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[2]->ticks == 1);

    fixture.scripts[1]->behavior = [] { return Status::Failure; };
    tree.initialize();
    CHECK(tree.tick() == Status::Failure);  // 失敗 2
  }

  // ParallelAll の max_failures の既定は 1
  {
    Fixture fixture;
    auto tree_pointer = fixture.build("<ParallelAll><S/><S/></ParallelAll>");
    Tree& tree = *tree_pointer;
    fixture.scripts[0]->behavior = [] { return Status::Failure; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };
    CHECK(tree.tick() == Status::Running);  // 失敗しても残りを待つ

    fixture.scripts[1]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Failure);
  }

  // Switch: 入るときだけ値で子を選び、実行中に値が変わっても切り替えない
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    auto tree_pointer = fixture.build(
        "<Switch3 variable='{mode}' case_1='1' case_2='2' case_3='3'><S/><S/><S/><S/></Switch3>",
        blackboard,
        "<Variable name='mode' type='int' initial_value='2'/>");
    Tree& tree = *tree_pointer;
    for (auto* script : fixture.scripts) script->behavior = [] { return Status::Running; };

    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 1);

    tree.post([](Blackboard& blackboard) { blackboard.set<int64_t>("mode", 7); });
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 2 && fixture.scripts[1]->halts == 0 && fixture.scripts[3]->ticks == 0);

    fixture.scripts[1]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Success);

    // 次に入るときに選び直す
    tree.initialize();
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[3]->ticks == 1);  // default

    fixture.scripts[3]->behavior = [] { return Status::Failure; };
    CHECK(tree.tick() == Status::Failure);
  }

  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set<std::string>("cmd", "open");
    auto tree_pointer = fixture.build("<Switch variable='{cmd}' case_1='open' case_2='close'><S/><S/><AlwaysFailure/></Switch>", blackboard, "<Variable name='cmd' type='string'/>");
    Tree& tree = *tree_pointer;
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Success && fixture.scripts[0]->ticks == 1);

    // case の値は変数の型に合わせて読む
    auto second_blackboard = std::make_shared<Blackboard>();
    second_blackboard->set<std::string>("line", "2");
    Fixture other_fixture;
    auto other_tree_pointer = other_fixture.build("<Switch2 variable='{line}' case_1='1' case_2='2'><S/><S/><S/></Switch2>", second_blackboard, "<Variable name='line' type='string'/>");
    Tree& other_tree = *other_tree_pointer;
    CHECK(other_tree.tick() == Status::Success && other_fixture.scripts[1]->ticks == 1);

    auto third_blackboard = std::make_shared<Blackboard>();
    third_blackboard->set<int64_t>("n", 1);
    CHECK(has(error_of([&] {
                other_fixture.build("<Switch variable='{n}' case_1='one'><S/><S/></Switch>", third_blackboard, "<Variable name='n' type='int'/>");
              }),
              "case 'one' is not a int"));

    CHECK(has(error_of([&] { other_fixture.build("<Switch2 variable='{x}' case_1='1'><S/><S/></Switch2>"); }), "requires case_1 .. case_2"));
    CHECK(has(error_of([&] { other_fixture.build("<Switch variable='{x}' case_1='1'><S/></Switch>"); }), "needs 2 children"));
  }

  // 別名と組み込みの葉
  {
    Fixture fixture;
    auto tree_pointer = fixture.build(
        "<Sequence><RetryUntilSuccessful num_attempts='3'><S/></RetryUntilSuccessful>"
        "<Delay delay_msec='0'><AlwaysSuccess/></Delay><Inverter><AlwaysFailure/></Inverter></Sequence>");
    Tree& tree = *tree_pointer;

    int count = 0;
    fixture.scripts[0]->behavior = [&] { return ++count < 3 ? Status::Failure : Status::Success; };

    // Retry が入り直した S は次の tick に tick される
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 3);
  }

  {
    Fixture fixture;
    auto tree_pointer = fixture.build("<Sequence><Sleep milliseconds='30'/><S/></Sequence>");
    Tree& tree = *tree_pointer;
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 0);

    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Success);

    // ユーザーの登録が組み込みより優先
    Fixture other_fixture;
    struct No : Action {
      Status tick(Context&) override { return Status::Failure; }
    };
    other_fixture.builder.register_node<No>("AlwaysSuccess");

    auto other_tree = other_fixture.build("<AlwaysSuccess/>");
    CHECK(other_tree->tick() == Status::Failure);
  }


  // Switch で始まる名前の登録ノードは、Switch ではなく登録ノードとして扱う
  {
    Fixture fixture;
    struct SwitchLight : Action {
      Status tick(Context&) override { return Status::Success; }
    };
    fixture.builder.register_node<SwitchLight>("SwitchLight");
    CHECK(fixture.build("<SwitchLight/>")->tick() == Status::Success);

    // 登録していなければ未知の要素
    Fixture other_fixture;
    CHECK(has(error_of([&] { other_fixture.build("<SwitchLamp/>"); }), "SwitchLamp"));

    // Switch の後ろが数字なら Switch として読み、N は 1 以上
    CHECK(has(error_of([&] { other_fixture.build("<Switch0 variable='{x}'><S/></Switch0>"); }), "unknown element <Switch0>"));
  }

  return report();
}
