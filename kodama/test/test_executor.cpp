#include <chrono>
#include <thread>

#include "helpers.hpp"

using namespace test;

int main() {
  // Sequence は実行中の子から再開し、前の子を再 tick しない
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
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

    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 1);
    CHECK(fixture.scripts[1]->ticks == 3);
    CHECK(fixture.scripts[2]->ticks == 1);

    CHECK(tip.tick() == Status::Success);  // 最初からやり直す
    CHECK(fixture.scripts[0]->ticks == 2);
  }

  // ReactiveSequence: 条件が反転 -> 実行中のアクションを halt
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.blackboard().set("x", 1);
    tip.begin(Kind::ReactiveSequence);
      tip.leaf("IsPositive", { { "x", "{x}" } });
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Running; };
    for (int index = 0; index < 100; index++) CHECK(tip.tick() == Status::Running);
    CHECK(fixture.conditions[0]->evaluations == 1);  // メモ化: x は変化していない

    tip.blackboard().set("x", -1);
    CHECK(tip.tick() == Status::Failure);
    CHECK(fixture.conditions[0]->evaluations == 2);
    CHECK(fixture.scripts[0]->halts == 1);

    tip.blackboard().set("x", 5);
    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.conditions[0]->evaluations == 3);
  }

  // ReactiveFallback: 優先度の高い分岐が、実行中の低い分岐を横取りする
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.blackboard().set("danger", 0);
    tip.begin(Kind::ReactiveFallback);
      tip.begin(Kind::Sequence);
        tip.leaf("IsPositive", { { "x", "{danger}" } });
        tip.leaf("S", {});
      tip.end();
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Running; };  // 退避
    fixture.scripts[1]->behavior = [] { return Status::Running; };  // 巡回
    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 1);

    tip.blackboard().set("danger", 1);
    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 1);
    CHECK(fixture.scripts[1]->halts == 1);
  }

  // スレッドを使わない Timeout
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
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
    TestTree tip(fixture.registry);
    tip.begin(Kind::Timeout, 0);
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tip.tick() == Status::Failure);
    CHECK(fixture.scripts[0]->ticks == 0);
  }

  // 実行中パスは途中のノードを飛ばす
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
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

  // Repeat / Retry
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.begin(Kind::Repeat, 5);
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 5);

    Fixture other_fixture;
    TestTree other_tree(other_fixture.registry);
    other_tree.begin(Kind::Retry, 3);
      other_tree.leaf("S", {});
    other_tree.end();
    other_tree.finalize();

    other_fixture.scripts[0]->behavior = [] { return Status::Failure; };
    CHECK(other_tree.tick() == Status::Failure);
    CHECK(other_fixture.scripts[0]->ticks == 3);
  }

  // SequenceWithMemory は失敗した子から再開する
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.begin(Kind::SequenceWithMemory);
      tip.leaf("S", {});
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [&] { return ++count < 2 ? Status::Failure : Status::Success; };

    CHECK(tip.tick() == Status::Failure);
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 1);
  }

  // Parallel
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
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

  // 高速パス: アクションがガードの入力に書き込む -> 次の tick で再評価が必要
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.blackboard().set("x", 1);
    auto* slot = tip.blackboard().slot<int>("x");
    tip.begin(Kind::ReactiveSequence);
      tip.leaf("IsPositive", { { "x", "{x}" } });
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
    CHECK(fixture.conditions[0]->evaluations == 1);  // tick 2 ではスキップ
    CHECK(tip.tick() == Status::Running);            // tick 3 中にアクションがガードを反転させる
    CHECK(tip.tick() == Status::Failure);            // tick 4 でそれを検出する
    CHECK(fixture.scripts[0]->halts == 1);
  }

  // Delay: 待機が終わるまで Running、その後子を1回実行する
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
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

    CHECK(tip.tick() == Status::Running);  // 再突入で新たな待機が始まる
    CHECK(fixture.scripts[0]->ticks == 1);
  }

  // KeepRunningUntilFailure
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.begin(Kind::KeepRunningUntilFailure);
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [&] { return ++count < 3 ? Status::Success : Status::Failure; };

    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Failure);
  }

  // reactive ガード下で分岐が実行中の Parallel: ガードが反転 -> 全分岐を halt
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.blackboard().set("ok", 1);
    tip.begin(Kind::ReactiveSequence);
      tip.leaf("IsPositive", { { "x", "{ok}" } });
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
    CHECK(fixture.scripts[1]->ticks == 5);
    CHECK(fixture.scripts[2]->ticks == 5);

    tip.blackboard().set("ok", -1);
    CHECK(tip.tick() == Status::Failure);
    CHECK(fixture.scripts[1]->halts == 1);
    CHECK(fixture.scripts[2]->halts == 1);

    tip.blackboard().set("ok", 1);
    CHECK(tip.tick() == Status::Running);  // 最初からやり直す
    CHECK(fixture.scripts[0]->ticks == 2);
  }

  // 深いチェーン: 深さ 50 のリーフが実行中、完了後に次の兄弟が実行される
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    for (int index = 0; index < 50; index++) tip.begin(Kind::Sequence);
    tip.leaf("S", {});
    tip.leaf("S", {});
    for (int index = 0; index < 50; index++) tip.end();
    tip.finalize();

    int count = 0;
    fixture.scripts[0]->behavior = [&] { return ++count < 4 ? Status::Running : Status::Success; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };

    for (int index = 0; index < 3; index++) CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 0);

    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[0]->ticks == 4);
    CHECK(fixture.scripts[1]->ticks == 1);

    tip.halt();
    CHECK(fixture.scripts[1]->halts == 1);
  }

  // ネストした reactive: 内側のガードの変化は内側の分岐だけをやり直す
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.blackboard().set("a", 1);
    tip.blackboard().set("b", 1);
    tip.begin(Kind::ReactiveSequence);
      tip.leaf("IsPositive", { { "x", "{a}" } });
      tip.begin(Kind::Sequence);
        tip.leaf("S", {});
        tip.begin(Kind::Fallback);
          tip.begin(Kind::ReactiveSequence);
            tip.leaf("IsPositive", { { "x", "{b}" } });
            tip.leaf("S", {});
          tip.end();
          tip.leaf("S", {});
        tip.end();
      tip.end();
    tip.end();
    tip.finalize();

    fixture.scripts[0]->behavior = [] { return Status::Success; };
    fixture.scripts[1]->behavior = [] { return Status::Running; };
    fixture.scripts[2]->behavior = [] { return Status::Running; };

    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 1);
    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[1]->ticks == 2);

    tip.blackboard().set("b", -1);
    CHECK(tip.tick() == Status::Running);
    CHECK(fixture.scripts[1]->halts == 1);
    CHECK(fixture.scripts[2]->ticks == 1);
    CHECK(fixture.scripts[0]->ticks == 1);  // 外側の Sequence はやり直されていない

    tip.blackboard().set("a", -1);
    CHECK(tip.tick() == Status::Failure);
    CHECK(fixture.scripts[2]->halts == 1);
  }

  // Sequence 内の Delay と、実行中の子を囲む Repeat
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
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
    CHECK(tip.tick() == Status::Running);  // delay 完了、S0 成功、S1 実行中
    CHECK(tip.tick() == Status::Running);  // S1 成功 -> 2周目で再び delay

    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    CHECK(tip.tick() == Status::Running);
    CHECK(tip.tick() == Status::Success);
    CHECK(fixture.scripts[0]->ticks == 2);
    CHECK(fixture.scripts[1]->ticks == 4);
  }

  // 仮想時計: Delay と Timeout は差し替えた時計で進む
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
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
    CHECK(tip.tick() == Status::Running && fixture.scripts[0]->ticks == 1 && fixture.scripts[1]->ticks == 1);

    virtual_time += std::chrono::milliseconds(49);
    CHECK(tip.tick() == Status::Running);

    virtual_time += std::chrono::milliseconds(1);
    CHECK(tip.tick() == Status::Failure && fixture.scripts[1]->halts == 1);
  }

  // start: 入ったときだけ tick の前に呼ばれ、再開では呼ばれない
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.begin(Kind::ReactiveSequence);
      tip.leaf("S", {});
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    Script& guard = *fixture.scripts[0];
    Script& action = *fixture.scripts[1];
    bool guard_ok = true;
    guard.behavior = [&] { return guard_ok ? Status::Success : Status::Failure; };
    action.behavior = [] { return Status::Running; };

    CHECK(tip.tick() == Status::Running);
    CHECK(action.starts == 1 && action.ticks == 1 && action.ticks_at_start == 0);
    CHECK(guard.starts == 1 && guard.ticks == 1);

    CHECK(tip.tick() == Status::Running);
    CHECK(action.starts == 1 && action.ticks == 2);  // 再開は tick だけ
    CHECK(guard.starts == 2 && guard.ticks == 2);    // pure でないガードは毎回入り直す

    action.behavior = [] { return Status::Success; };
    CHECK(tip.tick() == Status::Success);
    CHECK(action.starts == 1 && action.ticks == 3);

    // 完了後に入り直すと start から
    action.behavior = [] { return Status::Running; };
    CHECK(tip.tick() == Status::Running);
    CHECK(action.starts == 2 && action.ticks_at_start == 3);

    // halt のあとに入り直しても start から
    guard_ok = false;
    CHECK(tip.tick() == Status::Failure && action.halts == 1);
    guard_ok = true;
    CHECK(tip.tick() == Status::Running && action.starts == 3);
  }

  // 組み込みの Sleep は入るたびに待ち時間を測り直す
  {
    Fixture fixture;
    TestTree tip(fixture.registry);
    tip.begin(Kind::Sequence);
      tip.leaf("Sleep", { { "msec", "100" } });
      tip.leaf("S", {});
    tip.end();
    tip.finalize();

    static Clock::time_point virtual_time{};
    tip->set_clock([](void*) { return virtual_time; }, nullptr);

    CHECK(tip.tick() == Status::Running);
    virtual_time += std::chrono::milliseconds(60);
    tip.halt();

    CHECK(tip.tick() == Status::Running);
    virtual_time += std::chrono::milliseconds(60);
    CHECK(tip.tick() == Status::Running);  // halt 前の 60ms は数えない

    virtual_time += std::chrono::milliseconds(40);
    CHECK(tip.tick() == Status::Success && fixture.scripts[0]->ticks == 1);
  }

  return report();
}
