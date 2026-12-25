#include <chrono>
#include <stdexcept>
#include <thread>

#include "support/helpers.hpp"

using namespace test;

// すぐ終わる葉. 入るたびに count を増やし、ok に応じて終わる
struct Quick : SyncAction {
  In<int> ok{this, "ok", 1};
  Out<int> count{this, "count"};
  inline static int ticks = 0;

  NodeResult tick() override {
    ticks++;
    count.set(ticks);
    return done(*ok ? Status::Success : Status::Failure);
  }
};

// 呼ばれた順を log に残す SyncAction。id が throw_id なら1回だけ例外を投げる
struct Mark : SyncAction {
  In<int> id{this, "id"};
  In<int> ok{this, "ok", 1};
  inline static std::string log;
  inline static int throw_id = 0;

  NodeResult tick() override {
    log += "t" + std::to_string(*id) + " ";
    if (*id == throw_id) {
      throw_id = 0;
      throw std::runtime_error("mark");
    }
    return done(*ok ? Status::Success : Status::Failure);
  }

  void halt() override { log += "h" + std::to_string(*id) + " "; }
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

    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[1]->starts == 1 && fixture.scripts[1]->ticks == 1 && fixture.scripts[1]->ticks_at_start == 0);
    CHECK(tip->running_path().empty());

    // 積まれただけで始まっていない Action は、止めても halt() されない
    tip->initialize();
    CHECK(tip.tick() == Status::Running);
    tip.halt();
    CHECK(fixture.scripts[1]->halts == 0 && fixture.scripts[1]->starts == 1);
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
    auto tree = fixture.build("<While if='IsPositive(x: x)' loop_count='1' else='Success'><S/></While>", blackboard);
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

    // loop_count='1' なら、子が終わればその結果を返す（else ではない）
    blackboard->set("x", 1);
    action.behavior = [] { return Status::Failure; };
    tree->initialize();
    CHECK(tree->tick() == Status::Failure);
    action.behavior = [] { return Status::Success; };
    tree->initialize();
    CHECK(tree->tick() == Status::Success);
    CHECK(action.halts == 1);
  }

  // While: 子が Success なら、条件が真のうちは loop_count 回まで入り直す。子が Failure なら Failure
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);
    auto tree = fixture.build("<While if='IsPositive(x: x)' loop_count='3'><S/></While>", blackboard);
    Script& action = *fixture.scripts[0];

    // Action は 1 tick に 1 回なので、入り直しは次の tick に回る
    CHECK(tree->tick() == Status::Running);
    CHECK(tree->tick() == Status::Running);
    CHECK(tree->tick() == Status::Success);
    CHECK(action.ticks == 3);

    tree->initialize();
    CHECK(tree->tick() == Status::Running);
    action.behavior = [] { return Status::Failure; };
    CHECK(tree->tick() == Status::Failure);
    CHECK(action.ticks == 5);

    // 入り直す前に偽になれば else
    action.behavior = [&] {
      blackboard->set("x", -1);
      return Status::Success;
    };
    tree->initialize();
    CHECK(tree->tick() == Status::Failure);
    CHECK(action.ticks == 6 && action.halts == 0);
  }

  // While: loop_count を書かなければ無限
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);
    auto tree = fixture.build("<While if='IsPositive(x: x)'><S/></While>", blackboard);
    for (int tick = 0; tick < 100; tick++) CHECK(tree->tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 100);

    blackboard->set("x", -1);
    CHECK(tree->tick() == Status::Failure);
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

  // 根の Timeout: 入る前に検査されず、やり直すと新しい期限で入る
  {
    Fixture fixture;
    auto tree = fixture.build("<Timeout milliseconds='10'><S/></Timeout>");
    static Clock::time_point virtual_time = Clock::time_point{} + std::chrono::seconds(1);
    tree->set_clock([](void*) { return virtual_time; }, nullptr);
    Script& action = *fixture.scripts[0];
    action.behavior = [] { return Status::Running; };

    CHECK(tree->tick() == Status::Running && action.ticks == 1);
    virtual_time += std::chrono::milliseconds(10);
    CHECK(tree->tick() == Status::Failure && action.halts == 1);

    tree->initialize();
    CHECK(tree->tick() == Status::Running && action.ticks == 2);
    virtual_time += std::chrono::milliseconds(9);
    CHECK(tree->tick() == Status::Running && action.ticks == 3);
    virtual_time += std::chrono::milliseconds(1);
    CHECK(tree->tick() == Status::Failure && action.halts == 2);
  }

  // Parallel の子の根が While・Timeout でも、最初の tick に入る。While の条件はその tick に1回だけ評価する
  {
    Fixture fixture;
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);
    auto tree = fixture.build(
        "<Parallel><While if='IsPositive(x: x)'><S/></While><Timeout milliseconds='10'><S/></Timeout></Parallel>", blackboard);
    static Clock::time_point virtual_time = Clock::time_point{} + std::chrono::seconds(1);
    tree->set_clock([](void*) { return virtual_time; }, nullptr);
    fixture.scripts[0]->behavior = [] { return Status::Running; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };

    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 1);
    CHECK(fixture.conditions[0]->evaluations == 1);

    CHECK(tree->tick() == Status::Running);
    CHECK(fixture.conditions[0]->evaluations == 2);

    virtual_time += std::chrono::milliseconds(10);
    tree->tick();
    CHECK(fixture.scripts[1]->halts == 1 && fixture.scripts[1]->ticks == 2);
  }

  // start() した strand は最初の tick の前でも実行中。tick の前に halt() すれば何も始めない
  {
    Fixture fixture;
    auto tree = fixture.build("<S/>");
    Strand strand(*tree);
    strand.start(0);
    CHECK(strand.is_running() && strand.path().empty());

    strand.halt();
    CHECK(!strand.is_running());
    CHECK(fixture.scripts[0]->starts == 0 && fixture.scripts[0]->halts == 0);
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
    tip.begin("While", { { "if", "IsPositive(x: ok)" }, { "loop_count", "1" } });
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

  // AlwaysSuccess・AlwaysFailure は SyncAction なので、最適化の有無によらず Action の枠を使わない。
  // 子が1つの Parallel は最適化で外れ、Action の枠を使わなくなる
  {
    struct Case {
      std::string body;
      std::string without_optimization;
      std::string with_optimization;
    };
    const Case cases[] = {
        {"<Sequence><S/><AlwaysFailure/></Sequence>", "FFF", "FFF"},
        {"<Sequence><S/><AlwaysSuccess/><S/></Sequence>", "RSR", "RSR"},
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

  // 複数の定義ファイル: SubTree はファイルをまたいで引け、エラーは要素のあるファイルを指す
  {
    Fixture fixture;
    const std::string main_xml = "<Kodama><Tree id='Main'><Sequence><SubTree id='Work'/><S/></Sequence></Tree></Kodama>";
    const std::string work_xml = "<Kodama><Tree id='Work'><S/></Tree></Kodama>";

    Collector::current = &fixture;
    auto tree = fixture.builder.build({{main_xml, "main.xml"}, {work_xml, "work.xml"}}, "Main");
    Collector::current = nullptr;
    CHECK(fixture.scripts.size() == 2);
    for (Script* script : fixture.scripts) script->behavior = [] { return Status::Success; };
    while (tree->tick() == Status::Running) {}
    CHECK(fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 1);

    CHECK(has(error_of([&] { fixture.builder.build({{main_xml, "main.xml"}}, "Main"); }), "main.xml:1:35: unknown tree 'Work'"));
    CHECK(has(error_of([&] { fixture.builder.build({{main_xml, "main.xml"}, {"<Kodama><Tree id='Work'><Nope/></Tree></Kodama>", "work.xml"}}, "Main"); }),
              "work.xml:1:25: unknown node type 'Nope'"));
  }

  // SyncAction は Action の枠を使わず、同じ tick の中で続けて tick される
  {
    Fixture fixture;
    fixture.builder.register_node<Quick>("Quick");
    auto blackboard = std::make_shared<Blackboard>();
    auto tree = fixture.build("<Sequence><Quick count='{c}'/><Quick count='{c}'/><S/><Quick count='{c}'/><S/><Quick count='{n}'/></Sequence>", blackboard);

    Quick::ticks = 0;
    CHECK(tree->tick() == Status::Running);  // Quick 2つと S0 が進み、S0 のあとの Quick も同じ tick に進む
    CHECK(Quick::ticks == 3 && fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 0);
    CHECK(tree->tick() == Status::Success);  // S1 と最後の Quick
    CHECK(Quick::ticks == 4 && fixture.scripts[1]->ticks == 1);
    CHECK(blackboard->get<int>("n") == 4);
  }

  // SyncAction の Failure で Fallback が次の子に進み、Running の Action の前でも止まらない
  {
    Fixture fixture;
    fixture.builder.register_node<Quick>("Quick");
    auto tree = fixture.build("<Fallback><Quick ok='0' count='{c}'/><Quick ok='0' count='{c}'/><Quick ok='1' count='{c}'/><S/></Fallback>");

    Quick::ticks = 0;
    CHECK(tree->tick() == Status::Success);  // 1 tick で終わる
    CHECK(Quick::ticks == 3 && fixture.scripts[0]->ticks == 0);
  }

  // 子が例外を投げたあとも、まとめた木はまとめない木と同じに動く。
  // 次の tick は投げた子から再開し、割り込まれたら投げた子から halt する
  {
    const std::string body =
        "<While if='g &gt; 0' loop_count='1'><Sequence>"
        "<Mark id='1'/><Mark id='2'/><Fallback><Mark id='3' ok='0'/><Mark id='4'/></Fallback><Mark id='5'/>"
        "</Sequence></While>";

    // after: 例外のあと次の tick の前にすること。0 なにもしない、1 割り込む、2 halt する
    auto run = [&](bool optimization, int after) {
      Fixture fixture;
      fixture.builder.set_optimization(optimization);
      fixture.builder.register_node<Mark>("Mark");
      auto blackboard = std::make_shared<Blackboard>();
      auto tree = fixture.build(body, blackboard, "<Variable name='g' type='int' initial_value='1'/>");

      Mark::log.clear();
      Mark::throw_id = 4;
      bool thrown = false;
      try {
        tree->tick();
      } catch (const std::runtime_error&) {
        thrown = true;
      }
      Mark::log += thrown ? "| " : "(not thrown) | ";

      if (after == 1) blackboard->set("g", int64_t{0});
      if (after == 2) {
        tree->halt();
        tree->initialize();
      }

      for (int tick = 0; tick < 2; tick++) {
        if (tree->running_path().empty()) tree->initialize();
        Mark::log += std::string("IRSF").substr((int)tree->tick(), 1) + " ";
      }
      return Mark::log;
    };

    const char* expected[] = {
        "t1 t2 t3 t4 | t4 t5 S t1 t2 t3 t4 t5 S ",
        "t1 t2 t3 t4 | h4 F F ",
        "t1 t2 t3 t4 | h4 t1 t2 t3 t4 t5 S t1 t2 t3 t4 t5 S ",
    };
    for (int after = 0; after < 3; after++) {
      for (bool optimization : {false, true}) {
        const std::string log = run(optimization, after);
        if (log != expected[after]) std::printf("  after=%d (optimization %s): %s\n", after, optimization ? "on" : "off", log.c_str());
        CHECK(log == expected[after]);
      }
    }
  }

  // SyncAction は子を持てない
  {
    Fixture fixture;
    fixture.builder.register_node<Quick>("Quick");
    CHECK(has(error_of([&] { fixture.build("<Quick count='{c}'><S/></Quick>"); }), "'Quick' is an action and cannot have a child"));
  }

  return report();
}
