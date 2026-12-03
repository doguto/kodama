#include <string>
#include <thread>

#include "xml_helpers.hpp"

using namespace test;

static std::string error_of(const std::function<void()>& action) {
  try {
    action();
  } catch (const Error& error) {
    return error.what();
  }

  return "";
}

static bool has(const std::string& text, const std::string& part) {
  if (text.find(part) != std::string::npos) return true;

  std::printf("  got: %s\n", text.c_str());
  return false;
}

static std::shared_ptr<const TreeDefinition> definition(const std::string& body, const std::string& variables = "") {
  return TreeFile::parse("<Kodama>" + variables + "<Tree id='A'>" + body + "</Tree></Kodama>", "t.xml").main();
}

// 条件が成り立ち、しかもトリガーが新しく来たら子を最初からやり直す
struct Retrigger : Decorator {
  In<bool> condition;
  In<int64_t> trigger;
  int64_t seen = 0;
  int ticks = 0, halts = 0;

  Retrigger(Binder& binder) : condition(binder.in<bool>("if")), trigger(binder.in<int64_t>("trigger")) {}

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

static Retrigger* retrigger_instance = nullptr;

// 子の結果を数えて、n 回成功したら Success
struct CountSuccess : Decorator {
  In<int> threshold;
  int got = 0;

  CountSuccess(Binder& binder) : threshold(binder.in<int>("n")) {}

  void start(Context&) override { got = 0; }

  Status tick(Context&, Child& child) override {
    Status status = child.tick();
    if (status == Status::Success && ++got >= *threshold) return Status::Success;
    if (status == Status::Failure) return Status::Failure;
    return Status::Running;
  }
};

int main() {
  // 独自デコレータ: 子の続きから再開・やり直し・halt
  {
    Fixture fixture;
    fixture.registry.add("Retrigger", [](Binder& binder) {
      auto created = std::make_unique<Retrigger>(binder);
      retrigger_instance = created.get();
      return created;
    });

    auto blackboard = std::make_shared<Blackboard>();
    Tree tree(
        definition(
            "<Sequence><Retrigger if='{go}' trigger='{trig}'><Sequence><S/><S/></Sequence></Retrigger><S/></Sequence>",
            "<Variable name='go' type='bool' initial_value='true'/><Variable name='trig' type='int' initial_value='0'/>"),
        fixture.registry,
        blackboard);
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };

    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 2);  // 子は続きから
    CHECK(retrigger_instance->ticks == 2);                                    // デコレータは毎 tick 呼ばれる

    tree.post([](Blackboard& blackboard) { blackboard.set<int64_t>("trig", 1); });
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[1]->halts == 1 && fixture.scripts[0]->ticks == 2);  // 止めて最初から

    // 親が止めるとデコレータと子も止まる
    tree.halt();
    CHECK(retrigger_instance->halts == 1 && fixture.scripts[1]->halts == 2);

    // 子が終わればデコレータも終わり、次へ進む
    fixture.scripts[1]->behavior = [] { return Status::Success; };
    fixture.scripts[2]->behavior = [] { return Status::Running; };
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[2]->ticks == 1);

    // 条件が偽で子が動いていなければ Failure
    tree.halt();
    tree.post([](Blackboard& blackboard) { blackboard.set<bool>("go", false); });
    CHECK(tree.tick() == Status::Failure);
  }

  // デコレータが終わると、実行中の子は自動で止まる
  {
    Fixture fixture;
    fixture.registry.add<CountSuccess>("CountSuccess");
    Tree tree(definition("<CountSuccess n='2'><ReactiveSequence><AlwaysSuccess/><S/></ReactiveSequence></CountSuccess>"), fixture.registry);

    int count = 0;
    fixture.scripts[0]->behavior = [&] { return ++count % 2 ? Status::Running : Status::Success; };

    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Success);

    // 入り直すと start で数え直す
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Success);
  }

  // 葉とデコレータの取り違え
  {
    Fixture fixture;
    fixture.registry.add<CountSuccess>("CountSuccess");

    CHECK(has(error_of([&] { Tree tree(definition("<CountSuccess n='1'/>"), fixture.registry); }),
              "is a decorator and needs exactly one child"));
    CHECK(has(error_of([&] { Tree tree(definition("<S><S/></S>"), fixture.registry); }),
              "is a leaf and cannot have a child"));
    CHECK(has(error_of([&] { definition("<CountSuccess><S/><S/></CountSuccess>"); }),
              "must have exactly one child"));
  }

  // ParallelAll: 全部の子の終了を待ち、失敗が上限以上なら Failure
  {
    Fixture fixture;
    Tree tree(definition("<ParallelAll max_failures='2'><S/><S/><S/></ParallelAll>"), fixture.registry);
    fixture.scripts[0]->behavior = [] { return Status::Failure; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };
    fixture.scripts[2]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Running);

    fixture.scripts[1]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Success);  // 失敗 1 < 2
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[2]->ticks == 1);

    fixture.scripts[1]->behavior = [] { return Status::Failure; };
    CHECK(tree.tick() == Status::Failure);  // 失敗 2
  }

  // ParallelAll の max_failures の既定は 1
  {
    Fixture fixture;
    Tree tree(definition("<ParallelAll><S/><S/></ParallelAll>"), fixture.registry);
    fixture.scripts[0]->behavior = [] { return Status::Failure; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };
    CHECK(tree.tick() == Status::Running);  // 失敗しても残りを待つ

    fixture.scripts[1]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Failure);
  }

  // Switch: 値で子を選び、値が変わったら実行中の子を止めて切り替える
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    Tree tree(
        definition(
            "<Switch3 variable='{mode}' case_1='1' case_2='2' case_3='3'><S/><S/><S/><S/></Switch3>",
            "<Variable name='mode' type='int' initial_value='2'/>"),
        fixture.registry,
        blackboard);
    for (auto* script : fixture.scripts) script->behavior = [] { return Status::Running; };

    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 1);

    tree.post([](Blackboard& blackboard) { blackboard.set<int64_t>("mode", 7); });
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[1]->halts == 1 && fixture.scripts[3]->ticks == 1);  // default
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[3]->ticks == 2);

    fixture.scripts[3]->behavior = [] { return Status::Failure; };
    CHECK(tree.tick() == Status::Failure);
  }

  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set<std::string>("cmd", "open");
    Tree tree(
        definition("<Switch variable='{cmd}' case_1='open' case_2='close'><S/><S/><AlwaysFailure/></Switch>"),
        fixture.registry,
        blackboard);
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Success && fixture.scripts[0]->ticks == 1);

    // case の値は変数の型に合わせて読む
    auto second_blackboard = std::make_shared<Blackboard>();
    second_blackboard->set<std::string>("line", "2");
    Fixture other_fixture;
    Tree other_tree(
        definition("<Switch2 variable='{line}' case_1='1' case_2='2'><S/><S/><S/></Switch2>"),
        other_fixture.registry,
        second_blackboard);
    CHECK(other_tree.tick() == Status::Success && other_fixture.scripts[1]->ticks == 1);

    auto third_blackboard = std::make_shared<Blackboard>();
    third_blackboard->set<int64_t>("n", 1);
    CHECK(has(error_of([&] {
                Tree third_tree(
                    definition("<Switch variable='{n}' case_1='one'><S/><S/></Switch>"),
                    other_fixture.registry,
                    third_blackboard);
              }),
              "case 'one' is not a int"));

    CHECK(has(error_of([] { definition("<Switch2 variable='{x}' case_1='1'><S/><S/></Switch2>"); }), "requires case_1 .. case_2"));
    CHECK(has(error_of([] { definition("<Switch variable='{x}' case_1='1'><S/></Switch>"); }), "needs 2 children"));
  }

  // 別名と組み込みの葉
  {
    Fixture fixture;
    Tree tree(
        definition("<Sequence><RetryUntilSuccessful num_attempts='3'><S/></RetryUntilSuccessful>"
                   "<Delay delay_msec='0'><AlwaysSuccess/></Delay><Inverter><AlwaysFailure/></Inverter></Sequence>"),
        fixture.registry);

    int count = 0;
    fixture.scripts[0]->behavior = [&] { return ++count < 3 ? Status::Failure : Status::Success; };

    CHECK(tree.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 3);
  }

  {
    Fixture fixture;
    Tree tree(definition("<Sequence><Sleep msec='30'/><S/></Sequence>"), fixture.registry);
    CHECK(tree.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 0);

    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    CHECK(tree.tick() == Status::Success);

    // ユーザーの登録が組み込みより優先
    Fixture other_fixture;
    other_fixture.registry.add("AlwaysSuccess", [](Binder&) -> std::unique_ptr<Leaf> {
      struct No : Leaf {
        Status tick(Context&) override { return Status::Failure; }
      };
      return std::make_unique<No>();
    });

    Tree other_tree(definition("<AlwaysSuccess/>"), other_fixture.registry);
    CHECK(other_tree.tick() == Status::Failure);
  }

  return report();
}
