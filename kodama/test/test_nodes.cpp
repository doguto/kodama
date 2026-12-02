// 独自デコレータと、BT.CPP 由来の組み込みノード
#include <string>
#include <thread>

#include "xml_helpers.hpp"

using namespace test;

static std::string error_of(const std::function<void()>& f) {
  try {
    f();
  } catch (const Error& e) {
    return e.what();
  }
  return "";
}
static bool has(const std::string& s, const std::string& sub) {
  if (s.find(sub) != std::string::npos) return true;
  std::printf("  got: %s\n", s.c_str());
  return false;
}
static std::shared_ptr<const TreeDef> def(const std::string& body, const std::string& vars = "") {
  return TreeFile::parse("<kodama>" + vars + "<Tree id='A'>" + body + "</Tree></kodama>", "t.xml").main();
}

// 条件が成り立ち、しかもトリガーが新しく来たら子を最初からやり直す
struct Retrigger : Decorator {
  In<bool> cond;
  In<int64_t> trigger;
  int64_t seen = 0;
  int ticks = 0, halts = 0;
  Retrigger(Binder& b) : cond(b.in<bool>("if")), trigger(b.in<int64_t>("trigger")) {}
  Status tick(Ctx&, Child& child) override {
    ticks++;
    if (*trigger != seen) {
      seen = *trigger;
      if (child.running()) child.halt();
    }
    if (!*cond && !child.running()) return Status::Failure;
    return child.tick();
  }
  void halt() override { halts++; }
};
static Retrigger* g_rt = nullptr;

// 子の結果を数えて、n 回成功したら Success
struct CountSuccess : Decorator {
  In<int> n;
  int got = 0;
  CountSuccess(Binder& b) : n(b.in<int>("n")) {}
  Status tick(Ctx&, Child& child) override {
    Status s = child.tick();
    if (s == Status::Success && ++got >= *n) return Status::Success;
    if (s == Status::Failure) return Status::Failure;
    return Status::Running;
  }
};

int main() {
  // 1. 独自デコレータ: 子の続きから再開・やり直し・halt
  {
    Fixture f;
    f.R.add("Retrigger", [](Binder& b) { auto p = std::make_unique<Retrigger>(b); g_rt = p.get(); return p; });
    auto bb = std::make_shared<Blackboard>();
    Tree t(def("<Sequence><Retrigger if='{go}' trigger='{trig}'><Sequence><S/><S/></Sequence></Retrigger><S/></Sequence>",
               "<Var name='go' type='bool' init='true'/><Var name='trig' type='int' init='0'/>"),
           f.R, bb);
    f.S[0]->f = [] { return Status::Success; };
    f.S[1]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[0]->ticks == 1 && f.S[1]->ticks == 2);  // 子は続きから
    CHECK(g_rt->ticks == 2);                            // デコレータは毎 tick 呼ばれる
    t.post([](Blackboard& b) { b.set<int64_t>("trig", 1); });
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[1]->halts == 1 && f.S[0]->ticks == 2);  // 止めて最初から
    // 親が止めるとデコレータと子も止まる
    t.halt();
    CHECK(g_rt->halts == 1 && f.S[1]->halts == 2);
    // 子が終わればデコレータも終わり、次へ進む
    f.S[1]->f = [] { return Status::Success; };
    f.S[2]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[2]->ticks == 1);
    // 条件が偽で子が動いていなければ Failure
    t.halt();
    t.post([](Blackboard& b) { b.set<bool>("go", false); });
    CHECK(t.tick() == Status::Failure);
  }
  {
    // デコレータが終わると、実行中の子は自動で止まる
    Fixture f;
    f.R.add<CountSuccess>("CountSuccess");
    Tree t(def("<CountSuccess n='2'><ReactiveSequence><AlwaysSuccess/><S/></ReactiveSequence></CountSuccess>"), f.R);
    int n = 0;
    f.S[0]->f = [&] { return ++n % 2 ? Status::Running : Status::Success; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Success);
  }
  {
    // 葉とデコレータの取り違え
    Fixture f;
    f.R.add<CountSuccess>("CountSuccess");
    CHECK(has(error_of([&] { Tree t(def("<CountSuccess n='1'/>"), f.R); }), "is a decorator and needs exactly one child"));
    CHECK(has(error_of([&] { Tree t(def("<S><S/></S>"), f.R); }), "is a leaf and cannot have a child"));
    CHECK(has(error_of([&] { def("<CountSuccess><S/><S/></CountSuccess>"); }), "must have exactly one child"));
  }

  // 2. ParallelAll: 全部の子の終了を待ち、失敗が上限以上なら Failure
  {
    Fixture f;
    Tree t(def("<ParallelAll max_failures='2'><S/><S/><S/></ParallelAll>"), f.R);
    f.S[0]->f = [] { return Status::Failure; };
    f.S[1]->f = [] { return Status::Running; };
    f.S[2]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Running);
    f.S[1]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Success);  // 失敗 1 < 2
    CHECK(f.S[0]->ticks == 1 && f.S[2]->ticks == 1);
    f.S[1]->f = [] { return Status::Failure; };
    CHECK(t.tick() == Status::Failure);  // 失敗 2
  }
  {
    Fixture f;
    Tree t(def("<ParallelAll><S/><S/></ParallelAll>"), f.R);  // 既定は 1
    f.S[0]->f = [] { return Status::Failure; };
    f.S[1]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);  // 失敗しても残りを待つ
    f.S[1]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Failure);
  }

  // 3. Switch: 値で子を選び、値が変わったら実行中の子を止めて切り替える
  {
    Fixture f;
    auto bb = std::make_shared<Blackboard>();
    Tree t(def("<Switch3 variable='{mode}' case_1='1' case_2='2' case_3='3'><S/><S/><S/><S/></Switch3>",
               "<Var name='mode' type='int' init='2'/>"),
           f.R, bb);
    for (auto* s : f.S) s->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[1]->ticks == 1);
    t.post([](Blackboard& b) { b.set<int64_t>("mode", 7); });
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[1]->halts == 1 && f.S[3]->ticks == 1);  // default
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[3]->ticks == 2);
    f.S[3]->f = [] { return Status::Failure; };
    CHECK(t.tick() == Status::Failure);
  }
  {
    Fixture f;
    auto bb = std::make_shared<Blackboard>();
    bb->set<std::string>("cmd", "open");
    Tree t(def("<Switch variable='{cmd}' case_1='open' case_2='close'><S/><S/><AlwaysFailure/></Switch>"), f.R, bb);
    f.S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Success && f.S[0]->ticks == 1);
    // case の値は変数の型に合わせて読む
    auto bb2 = std::make_shared<Blackboard>();
    bb2->set<std::string>("line", "2");
    Fixture g;
    Tree u(def("<Switch2 variable='{line}' case_1='1' case_2='2'><S/><S/><S/></Switch2>"), g.R, bb2);
    CHECK(u.tick() == Status::Success && g.S[1]->ticks == 1);
    auto bb3 = std::make_shared<Blackboard>();
    bb3->set<int64_t>("n", 1);
    CHECK(has(error_of([&] { Tree v(def("<Switch variable='{n}' case_1='one'><S/><S/></Switch>"), g.R, bb3); }),
              "case 'one' is not a int"));
    CHECK(has(error_of([] { def("<Switch2 variable='{x}' case_1='1'><S/><S/></Switch2>"); }), "requires case_1 .. case_2"));
    CHECK(has(error_of([] { def("<Switch variable='{x}' case_1='1'><S/></Switch>"); }), "needs 2 children"));
  }

  // 4. 別名と組み込みの葉
  {
    Fixture f;
    Tree t(def("<Sequence><RetryUntilSuccessful num_attempts='3'><S/></RetryUntilSuccessful>"
               "<Delay delay_msec='0'><AlwaysSuccess/></Delay><Inverter><AlwaysFailure/></Inverter></Sequence>"),
           f.R);
    int n = 0;
    f.S[0]->f = [&] { return ++n < 3 ? Status::Failure : Status::Success; };
    CHECK(t.tick() == Status::Success);
    CHECK(f.S[0]->ticks == 3);
  }
  {
    Fixture f;
    Tree t(def("<Sequence><Sleep msec='30'/><S/></Sequence>"), f.R);
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[0]->ticks == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    CHECK(t.tick() == Status::Success);
    // ユーザーの登録が組み込みより優先
    Fixture g;
    g.R.add("AlwaysSuccess", [](Binder&) -> std::unique_ptr<Leaf> {
      struct No : Leaf { Status tick(Ctx&) override { return Status::Failure; } };
      return std::make_unique<No>();
    });
    Tree u(def("<AlwaysSuccess/>"), g.R);
    CHECK(u.tick() == Status::Failure);
  }
  return report();
}
