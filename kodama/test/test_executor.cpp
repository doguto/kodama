#include <chrono>
#include <thread>

#include "helpers.hpp"

using namespace test;

struct Transition {
  uint32_t node;
  Status previous, now;

  bool operator==(const Transition&) const = default;
};

struct RecordingTracer : Tracer {
  std::vector<Transition> transitions;

  void on_status(uint32_t node, Status previous, Status now, const Context&) override { transitions.push_back({node, previous, now}); }
};

int main() {
  // 定義ファイルどおりの木で実行系を確かめる。最適化は test_optimizer で確かめる
  Fixture::optimization = false;

  // Sequence は実行中の子から再開し、前の子を再 tick しない
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Sequence);
      tip.leaf("S", {});
      tip.leaf("S", {});
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [&] { return ++count < 3 ? Status::Running : Status::Success; };
    fixture.scripts[2]->behavior = [] { return Status::Success; };

    CHECK(tip.tick() == Status::Running);  // S0 が成功し、S1 は次の tick に回る
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 0);
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);  // S1 が成功し、S2 は次の tick に回る
    CHECK(fixture.scripts[1]->ticks == 3 && fixture.scripts[2]->ticks == 0);
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 1);
    CHECK(fixture.scripts[2]->ticks == 1);

    tip->initialize();
    CHECK(tip.tick() == Status::Running);  // 最初からやり直す
    CHECK(fixture.scripts[0]->ticks == 2);
  }

  // Action は 1 tick に1つだけ tick される。2つめは積まれて Running になり、次の tick に start と tick が呼ばれる
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Sequence);
      tip.leaf("S", {});
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 1);
    CHECK(fixture.scripts[1]->starts == 0 && fixture.scripts[1]->ticks == 0);
    CHECK(tip->running_path() == std::vector<uint32_t>({0, 2}));
    CHECK(tip->status(0) == Status::Running && tip->status(1) == Status::Success && tip->status(2) == Status::Running);

    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[1]->starts == 1 && fixture.scripts[1]->ticks == 1 && fixture.scripts[1]->ticks_at_start == 0);
    CHECK(tip->running_path().empty());
    CHECK(tip->status(0) == Status::Success && tip->status(2) == Status::Success);

    // 積まれただけで始まっていない Action は、止めても halt() されない
    tip->initialize();
    CHECK(tip.tick() == Status::Running);
    tip.halt();
    CHECK(fixture.scripts[1]->halts == 0 && fixture.scripts[1]->starts == 1);
    CHECK(tip->status(0) == Status::Idle && tip->status(2) == Status::Idle);
    CHECK(tip->status(1) == Status::Success);  // 終わったノードは結果のまま
  }

  // Script と定数は Action に数えない
  {
    Fixture fixture;
    auto tree = fixture.build(
        "<Sequence><Script code='a := 1'/><S/><Script code='a += 1'/><If if='false'><S/></If><Inverter><If if='a == 0' else='Failure'><S/></If></Inverter>"
        "<Repeat cycles='3'><Script code='a += 10'/></Repeat><Script code='a += 100'/></Sequence>",
        nullptr,
        "<Variable name='a' type='int'/>");

    CHECK(tree->tick() == Status::Success);
    CHECK(tree->blackboard().get<int64_t>("a") == 132);
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 0 && fixture.scripts[2]->ticks == 0);
  }

  // Parallel の子はそれぞれの strand で、1 tick に1つずつ Action を進める
  {
    Fixture fixture;
    auto tree = fixture.build(
        "<Sequence><S/><Parallel>"
        "<Sequence><S/><S/></Sequence>"
        "<Sequence><S/><S/><S/></Sequence>"
        "</Parallel></Sequence>");

    // 子の strand は S0 で使った枠を引き継ぐので、S0 のあとの tick に始まる
    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 0 && fixture.scripts[3]->ticks == 0);

    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 1 && fixture.scripts[2]->ticks == 0);
    CHECK(fixture.scripts[3]->ticks == 1 && fixture.scripts[4]->ticks == 0);

    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.scripts[2]->ticks == 1 && fixture.scripts[4]->ticks == 1 && fixture.scripts[5]->ticks == 0);

    CHECK(tree->tick() == Status::Success);
    CHECK(fixture.scripts[2]->ticks == 1 && fixture.scripts[5]->ticks == 1);
  }

  // While: 入るときに偽なら子に入らず else（既定は Failure）
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 0);
    auto tree = fixture.build(
        "<Sequence><While if='IsPositive(x: x)'><S/></While><While if='IsPositive(x: x)' else='Success'><S/></While></Sequence>", blackboard);

    CHECK(tree->tick() == Status::Failure);
    CHECK(fixture.scripts[0]->ticks == 0 && fixture.conditions[0]->evaluations == 1 && fixture.conditions[1]->evaluations == 0);

    auto other_tree = fixture.build("<While if='IsPositive(x: x)' else='Success'><S/></While>", blackboard);
    CHECK(other_tree->tick() == Status::Success);
    CHECK(fixture.scripts[2]->ticks == 0);
  }

  // While: 子の実行中も毎 tick 先に評価し、偽になったら子を halt して else を返す
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);
    auto tree = fixture.build("<While if='IsPositive(x: x)' else='Success'><S/></While>", blackboard);
    Script& action = *fixture.scripts[0];
    IsPositive& condition = *fixture.conditions[0];
    action.behavior = [] { return Status::Running; };

    CHECK(tree->tick() == Status::Running);
    CHECK(condition.evaluations == 1 && action.ticks == 1);
    CHECK(tree->tick() == Status::Running);
    CHECK(tree->tick() == Status::Running);
    CHECK(condition.evaluations == 3 && action.ticks == 3);

    blackboard->set("x", -1);
    CHECK(tree->tick() == Status::Success);
    CHECK(action.ticks == 3 && action.halts == 1);  // 偽になった tick では子を tick しない
    CHECK(tree->status(0) == Status::Success && tree->status(1) == Status::Idle);

    // 子が終われば、その結果を返す（else ではない）
    blackboard->set("x", 1);
    action.behavior = [] { return Status::Failure; };
    tree->initialize();
    CHECK(tree->tick() == Status::Failure);
    action.behavior = [] { return Status::Success; };
    tree->initialize();
    CHECK(tree->tick() == Status::Success);
    CHECK(action.halts == 1);
  }

  // While は根に近いものから評価し、外が偽なら内は評価しない。内が偽で終われば、同じ tick に次の Action へ進む
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("a", 1);
    blackboard->set("b", 1);
    auto tree = fixture.build(
        "<While if='IsPositive(x: a)'><Sequence><S/>"
        "<Fallback><While if='IsPositive(x: b)'><S/></While><S/></Fallback>"
        "</Sequence></While>",
        blackboard);
    IsPositive& outer = *fixture.conditions[0];
    IsPositive& inner = *fixture.conditions[1];
    fixture.scripts[1]->behavior = [] { return Status::Running; };
    fixture.scripts[2]->behavior = [] { return Status::Running; };

    CHECK(tree->tick() == Status::Running);  // S0 が成功し、S1 は次の tick に回る
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 0);
    CHECK(outer.evaluations == 1 && inner.evaluations == 1);

    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 1 && outer.evaluations == 2 && inner.evaluations == 2);

    blackboard->set("b", -1);
    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.scripts[1]->halts == 1 && fixture.scripts[1]->ticks == 1);
    CHECK(fixture.scripts[2]->ticks == 1);  // 内の While が止めただけなので、この tick の Action の枠は残っている
    CHECK(fixture.scripts[0]->ticks == 1);  // 外の Sequence はやり直されていない

    blackboard->set("b", 1);
    blackboard->set("a", -1);
    const int inner_before = inner.evaluations;
    CHECK(tree->tick() == Status::Failure);
    CHECK(fixture.scripts[2]->halts == 1 && fixture.scripts[2]->ticks == 1);
    CHECK(inner.evaluations == inner_before);
    CHECK(tree->running_path().empty());
  }

  // While の下で積まれただけの Action: 偽になれば、始まる前に外される
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);
    auto tree = fixture.build("<Sequence><S/><While if='IsPositive(x: x)'><S/></While></Sequence>", blackboard);

    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.conditions[0]->evaluations == 1 && fixture.scripts[1]->starts == 0);

    blackboard->set("x", 0);
    CHECK(tree->tick() == Status::Failure);
    CHECK(fixture.conditions[0]->evaluations == 2);
    CHECK(fixture.scripts[1]->starts == 0 && fixture.scripts[1]->ticks == 0 && fixture.scripts[1]->halts == 0);
  }

  // If: 入るときだけ評価する。else の既定は Success
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);
    auto tree = fixture.build(
        "<Sequence><If if='IsPositive(x: x)'><S/></If><If if='IsPositive(x: x)' else='Failure'><S/></If></Sequence>", blackboard);
    fixture.scripts[0]->behavior = [] { return Status::Running; };

    CHECK(tree->tick() == Status::Running);
    blackboard->set("x", -1);
    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.conditions[0]->evaluations == 1 && fixture.scripts[0]->ticks == 2);

    fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tree->tick() == Status::Failure);  // 2つめの If は入るときに偽
    CHECK(fixture.conditions[1]->evaluations == 1 && fixture.scripts[1]->ticks == 0);

    tree->initialize();
    CHECK(tree->tick() == Status::Failure);  // 1つめの If は偽で Success、2つめは Failure
    CHECK(fixture.conditions[0]->evaluations == 2 && fixture.scripts[0]->ticks == 3);
  }

  // スレッドを使わない Timeout
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Timeout, 20);
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Running; };
    CHECK(tip.tick() == Status::Running);

    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(tip.tick() == Status::Failure);
    CHECK(fixture.scripts[0]->halts == 1);
    CHECK(fixture.scripts[0]->ticks == 1);  // 期限切れ: 子より先に検査され、子は再 tick されない
  }

  // milliseconds <= 0 の Timeout は子を tick せずに失敗する
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Timeout, 0);
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tip.tick() == Status::Failure);
    CHECK(fixture.scripts[0]->ticks == 0);
  }

  // 実行中パスは途中のノードも含む
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Sequence);
      tip.begin(Kind::Inverter);
        tip.begin(Kind::Sequence);
          tip.leaf("S", {});
        tip.end();
      tip.end();
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Running; };
    CHECK(tip.tick() == Status::Running);
    CHECK(tip->running_path() == std::vector<uint32_t>({ 0, 1, 2, 3 }));

    tip.halt();
    CHECK(tip->running_path().empty());
    CHECK(fixture.scripts[0]->halts == 1);
  }

  // Repeat / Retry: 入り直した Action は次の tick に tick される
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Repeat, 5);
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Success; };
    for (int index = 0; index < 4; index++) {
      CHECK(tip.tick() == Status::Running);
      CHECK(fixture.scripts[0]->ticks == index + 1 && fixture.scripts[0]->starts == index + 1);
    }
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 5);

    Fixture other_fixture;
    TestTree other_tree(other_fixture);
    other_tree.begin(Kind::Retry, 3);
      other_tree.leaf("S", {});
    other_tree.end();
    other_tree.finalize();

    other_fixture.scripts[0]->behavior = [] { return Status::Failure; };
    CHECK(other_tree.tick() == Status::Running);
    CHECK(other_tree.tick() == Status::Running);
    CHECK(other_tree.tick() == Status::Failure);
    CHECK(other_fixture.scripts[0]->ticks == 3);
  }

  // SequenceWithMemory は失敗した子から再開する
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::SequenceWithMemory);
      tip.leaf("S", {});
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [&] { return ++count < 2 ? Status::Failure : Status::Success; };

    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Failure);
    tip->initialize();
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 1);
  }

  // Parallel
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Parallel, -1, 1);
      tip.leaf("S", {});
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [&] { return ++count < 3 ? Status::Running : Status::Success; };

    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 1);
  }

  // Action が While の条件の入力に書き込む -> 次の tick の検査で止まる
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.blackboard().set("x", 1);
    auto* slot = tip.blackboard().slot<int>("x");
    tip.begin("While", { { "if", "IsPositive(x: x)" } });
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [&] {
      if (++count == 3) {
        slot->value = -1;
        slot->bump();
      }
      return Status::Running;
    };

    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);  // tick 3 中にアクションが条件を反転させる
    CHECK(tip.tick() == Status::Failure);  // tick 4 の検査で見つける
    CHECK(fixture.scripts[0]->halts == 1 && fixture.scripts[0]->ticks == 3);
  }

  // Delay: 待機が終わるまで Running、その後子を1回実行する
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Delay, 20);
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 0);

    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 1);

    tip->initialize();
    CHECK(tip.tick() == Status::Running);  // 再突入で新たな待機が始まる
    CHECK(fixture.scripts[0]->ticks == 1);
  }

  // KeepRunningUntilFailure: 子が成功したら次の tick に入り直す
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::KeepRunningUntilFailure);
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [&] { return ++count < 3 ? Status::Success : Status::Failure; };

    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Failure);
    CHECK(fixture.scripts[0]->ticks == 3);
  }

  // While の下で分岐が実行中の Parallel: 偽になったら全分岐を halt
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.blackboard().set("ok", 1);
    tip.begin("While", { { "if", "IsPositive(x: ok)" } });
      tip.begin(Kind::Parallel, -1, 1);
        tip.begin(Kind::Sequence);
          tip.leaf("S", {});
          tip.leaf("S", {});
        tip.end();
        tip.begin(Kind::Timeout, 100000);
          tip.leaf("S", {});
        tip.end();
      tip.end();
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [&] { return ++count < 100 ? Status::Running : Status::Success; };
    fixture.scripts[2]->behavior = [] { return Status::Running; };

    for (int index = 0; index < 5; index++) CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 1);
    CHECK(fixture.scripts[1]->ticks == 4);
    CHECK(fixture.scripts[2]->ticks == 5);

    tip.blackboard().set("ok", -1);
    CHECK(tip.tick() == Status::Failure);
    CHECK(fixture.scripts[1]->halts == 1);
    CHECK(fixture.scripts[2]->halts == 1);

    tip.blackboard().set("ok", 1);
    tip->initialize();
    CHECK(tip.tick() == Status::Running);  // 最初からやり直す
    CHECK(fixture.scripts[0]->ticks == 2);
  }

  // 深いチェーン: 深さ 50 の Action が実行中、完了後に次の兄弟が実行される
  {
    Fixture fixture;
    TestTree tip(fixture);
    for (int index = 0; index < 50; index++) tip.begin(Kind::Sequence);
    tip.leaf("S", {});
    tip.leaf("S", {});
    for (int index = 0; index < 50; index++) tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [&] { return ++count < 4 ? Status::Running : Status::Success; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };

    for (int index = 0; index < 4; index++) CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 4);
    CHECK(fixture.scripts[1]->ticks == 0);

    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 1);

    tip.halt();
    CHECK(fixture.scripts[1]->halts == 1);
  }

  // Sequence 内の Delay と、実行中の子を囲む Repeat
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Repeat, 2);
      tip.begin(Kind::Sequence);
        tip.begin(Kind::Delay, 5);
          tip.leaf("S", {});
        tip.end();
        tip.leaf("S", {});
      tip.end();
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [&] { return ++count % 2 ? Status::Running : Status::Success; };

    CHECK(tip.tick() == Status::Running);
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    CHECK(tip.tick() == Status::Running);  // delay 完了、S0 成功、S1 は次の tick へ
    CHECK(tip.tick() == Status::Running);  // S1 実行中
    CHECK(tip.tick() == Status::Running);  // S1 成功 -> 2周目で再び delay

    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 2);
    CHECK(fixture.scripts[1]->ticks == 4);
  }

  // 仮想時計: Delay と Timeout は差し替えた時計で進む。Timeout の期限は入ったときから数える
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Sequence);
      tip.begin(Kind::Delay, 100);
        tip.leaf("S");
      tip.end();
      tip.begin(Kind::Timeout, 50);
        tip.leaf("S");
      tip.end();
    tip.end();
    tip.finalize();

    static Clock::time_point virtual_time{};
    tip->set_clock([](void*) { return virtual_time; }, nullptr);
    fixture.scripts[1]->behavior = [] { return Status::Running; };

    CHECK(tip.tick() == Status::Running);

    virtual_time += std::chrono::milliseconds(99);
    CHECK(tip.tick() == Status::Running && fixture.scripts[0]->ticks == 0);

    virtual_time += std::chrono::milliseconds(1);
    CHECK(tip.tick() == Status::Running && fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 0);
    CHECK(tip.tick() == Status::Running && fixture.scripts[1]->ticks == 1);

    virtual_time += std::chrono::milliseconds(49);
    CHECK(tip.tick() == Status::Running);

    virtual_time += std::chrono::milliseconds(1);
    CHECK(tip.tick() == Status::Failure && fixture.scripts[1]->halts == 1 && fixture.scripts[1]->ticks == 2);
  }

  // start: 入ったときだけ tick の前に呼ばれ、再開では呼ばれない
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.blackboard().set("ok", 1);
    tip.begin("While", { { "if", "IsPositive(x: ok)" } });
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    Script& action = *fixture.scripts[0];
    action.behavior = [] { return Status::Running; };

    CHECK(tip.tick() == Status::Running);
    CHECK(action.starts == 1 && action.ticks == 1 && action.ticks_at_start == 0);

    CHECK(tip.tick() == Status::Running);
    CHECK(action.starts == 1 && action.ticks == 2);  // 再開は tick だけ

    action.behavior = [] { return Status::Success; };
    CHECK(tip.tick() == Status::Success);
    CHECK(action.starts == 1 && action.ticks == 3);

    // 完了後に入り直すと start から
    action.behavior = [] { return Status::Running; };
    tip->initialize();
    CHECK(tip.tick() == Status::Running);
    CHECK(action.starts == 2 && action.ticks_at_start == 3);

    // halt のあとに入り直しても start から
    tip.blackboard().set("ok", 0);
    CHECK(tip.tick() == Status::Failure && action.halts == 1);
    tip.blackboard().set("ok", 1);
    tip->initialize();
    CHECK(tip.tick() == Status::Running && action.starts == 3);
  }

  // 組み込みの Sleep は入るたびに待ち時間を測り直す
  {
    Fixture fixture;
    TestTree tip(fixture);
    tip.begin(Kind::Sequence);
      tip.leaf("Sleep", { { "milliseconds", "100" } });
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    static Clock::time_point virtual_time{};
    tip->set_clock([](void*) { return virtual_time; }, nullptr);

    CHECK(tip.tick() == Status::Running);
    virtual_time += std::chrono::milliseconds(60);
    tip.halt();

    tip->initialize();
    CHECK(tip.tick() == Status::Running);
    virtual_time += std::chrono::milliseconds(60);
    CHECK(tip.tick() == Status::Running);  // halt 前の 60ms は数えない

    virtual_time += std::chrono::milliseconds(40);
    CHECK(tip.tick() == Status::Running && fixture.scripts[0]->ticks == 0);  // Sleep が成功し、S は次の tick へ
    CHECK(tip.tick() == Status::Success && fixture.scripts[0]->ticks == 1);
  }

  // Tracer: 積んだときに Running、外したときに結果、halt で Idle
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);
    auto tree = fixture.build("<While if='IsPositive(x: x)'><Sequence><S/><S/></Sequence></While>", blackboard);
    fixture.scripts[1]->behavior = [] { return Status::Running; };

    RecordingTracer tracer;
    tree->set_tracer(&tracer);

    // 根は build で積まれるので、tracer を付ける前に Running になっている
    CHECK(tree->status(0) == Status::Running);
    CHECK(tree->tick() == Status::Running);
    CHECK(tracer.transitions == std::vector<Transition>({
                                    {1, Status::Idle, Status::Running},
                                    {2, Status::Idle, Status::Running},
                                    {2, Status::Running, Status::Success},
                                    {3, Status::Idle, Status::Running},
                                }));

    tracer.transitions.clear();
    CHECK(tree->tick() == Status::Running);
    CHECK(tracer.transitions.empty());

    blackboard->set("x", 0);
    CHECK(tree->tick() == Status::Failure);
    CHECK(tracer.transitions == std::vector<Transition>({
                                    {3, Status::Running, Status::Idle},
                                    {1, Status::Running, Status::Idle},
                                    {0, Status::Running, Status::Failure},
                                }));
  }

  // AlwaysSuccess・AlwaysFailure は最適化しなければ Action として 1 tick 使い、最適化すると定数になって数えない。
  // 子が1つの Parallel も最適化で外れ、Action の枠を使わなくなる
  {
    struct Case {
      std::string body;
      std::string without_optimization;
      std::string with_optimization;
    };
    const Case cases[] = {
        {"<Sequence><S/><AlwaysFailure/></Sequence>", "RFR", "FFF"},
        {"<Sequence><S/><AlwaysSuccess/><S/></Sequence>", "RRS", "RSR"},
        {"<Sequence><S/><Parallel><Script code='a := 1'/></Parallel><S/></Sequence>", "RRS", "RSR"},
    };

    for (const Case& test_case : cases) {
      for (bool optimization : {false, true}) {
        Fixture fixture;
        fixture.builder.set_optimization(optimization);
        auto tree = fixture.build(test_case.body, nullptr, "<Variable name='a' type='int'/>");

        std::string results;
        for (int tick = 0; tick < 3; tick++) {
          if (tree->running_path().empty()) tree->initialize();
          results += "IRSF"[(int)tree->tick()];
        }

        const std::string& expected = optimization ? test_case.with_optimization : test_case.without_optimization;
        if (results != expected) std::printf("  %s (optimization %s): %s\n", test_case.body.c_str(), optimization ? "on" : "off", results.c_str());
        CHECK(results == expected);
      }
    }
  }

  return report();
}
