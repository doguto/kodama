// 組み込みノードと実行中パスによる実行の振る舞い。
#include <chrono>
#include <thread>

#include "helpers.hpp"

using namespace test;

int main() {
  // 1. Sequence は実行中の子から再開し、前の子を再 tick しない
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Sequence); t.leaf("S", {}); t.leaf("S", {}); t.leaf("S", {}); t.end(); t.finalize();
    int n = 0;
    f.S[0]->f = [] { return Status::Success; };
    f.S[1]->f = [&] { return ++n < 3 ? Status::Running : Status::Success; };
    f.S[2]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Success);
    CHECK(f.S[0]->ticks == 1); CHECK(f.S[1]->ticks == 3); CHECK(f.S[2]->ticks == 1);
    CHECK(t.tick() == Status::Success);  // 最初からやり直す
    CHECK(f.S[0]->ticks == 2);
  }
  // 2. ReactiveSequence: 条件が反転 -> 実行中のアクションを halt
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("x", 1);
    t.begin(Kind::ReactiveSequence); t.leaf("IsPositive", { { "x", "{x}" } }); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Running; };
    for (int i = 0; i < 100; i++) CHECK(t.tick() == Status::Running);
    CHECK(f.C[0]->evals == 1);  // メモ化: x は変化していない
    t.blackboard().set("x", -1);
    CHECK(t.tick() == Status::Failure);
    CHECK(f.C[0]->evals == 2);
    CHECK(f.S[0]->halts == 1);
    t.blackboard().set("x", 5);
    CHECK(t.tick() == Status::Running);
    CHECK(f.C[0]->evals == 3);
  }
  // 3. ReactiveFallback: 優先度の高い分岐が、実行中の低い分岐を横取りする
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("danger", 0);
    t.begin(Kind::ReactiveFallback);
      t.begin(Kind::Sequence); t.leaf("IsPositive", { { "x", "{danger}" } }); t.leaf("S", {}); t.end();
      t.leaf("S", {});
    t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Running; };  // 退避
    f.S[1]->f = [] { return Status::Running; };  // 巡回
    CHECK(t.tick() == Status::Running); CHECK(f.S[1]->ticks == 1);
    t.blackboard().set("danger", 1);
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[0]->ticks == 1); CHECK(f.S[1]->halts == 1);
  }
  // 4. スレッドを使わない Timeout
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Timeout, 20); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(t.tick() == Status::Failure);
    CHECK(f.S[0]->halts == 1);
    CHECK(f.S[0]->ticks == 1);  // 期限切れ: 子より先に検査され、子は再 tick されない
  }
  // 4b. msec <= 0 の Timeout は子を tick せずに失敗する
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Timeout, 0); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Failure);
    CHECK(f.S[0]->ticks == 0);
  }
  // 4c. 実行中パスは途中のノードを飛ばす
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Sequence); t.begin(Kind::Inverter); t.begin(Kind::Sequence);
    t.leaf("S", {});
    t.end(); t.end(); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(t->running_path() == std::vector<uint32_t>({ 0, 1, 2, 3 }));
    t.halt();
    CHECK(t->running_path().empty());
    CHECK(f.S[0]->halts == 1);
  }
  // 5. Repeat / Retry
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Repeat, 5); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Success); CHECK(f.S[0]->ticks == 5);
    Fixture g; TestTree u(g.R);
    u.begin(Kind::Retry, 3); u.leaf("S", {}); u.end(); u.finalize();
    g.S[0]->f = [] { return Status::Failure; };
    CHECK(u.tick() == Status::Failure); CHECK(g.S[0]->ticks == 3);
  }
  // 8. SequenceWithMemory は失敗した子から再開する
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::SequenceWithMemory); t.leaf("S", {}); t.leaf("S", {}); t.end(); t.finalize();
    int k = 0;
    f.S[0]->f = [] { return Status::Success; };
    f.S[1]->f = [&] { return ++k < 2 ? Status::Failure : Status::Success; };
    CHECK(t.tick() == Status::Failure);
    CHECK(t.tick() == Status::Success);
    CHECK(f.S[0]->ticks == 1);
  }
  // 9. Parallel
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Parallel, -1, 1); t.leaf("S", {}); t.leaf("S", {}); t.end(); t.finalize();
    int k = 0;
    f.S[0]->f = [] { return Status::Success; };
    f.S[1]->f = [&] { return ++k < 3 ? Status::Running : Status::Success; };
    CHECK(t.tick() == Status::Running); CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Success);
    CHECK(f.S[0]->ticks == 1);
  }
  // 10. 高速パス: アクションがガードの入力に書き込む -> 次の tick で再評価が必要
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("x", 1);
    auto* slot = t.blackboard().slot<int>("x");
    t.begin(Kind::ReactiveSequence); t.leaf("IsPositive", { { "x", "{x}" } }); t.leaf("S", {}); t.end(); t.finalize();
    int k = 0;
    f.S[0]->f = [&] { if (++k == 3) { slot->value = -1; slot->bump(); } return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(f.C[0]->evals == 1);          // tick 2 ではスキップ
    CHECK(t.tick() == Status::Running);  // tick 3 中にアクションがガードを反転させる
    CHECK(t.tick() == Status::Failure);  // tick 4 でそれを検出する
    CHECK(f.S[0]->halts == 1);
  }
  // 12. Delay: 待機が終わるまで Running、その後子を1回実行する
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Delay, 20); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[0]->ticks == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(t.tick() == Status::Success);
    CHECK(f.S[0]->ticks == 1);
    CHECK(t.tick() == Status::Running);  // 再突入で新たな待機が始まる
    CHECK(f.S[0]->ticks == 1);
  }
  // 13. KeepRunningUntilFailure
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::KeepRunningUntilFailure); t.leaf("S", {}); t.end(); t.finalize();
    int k = 0;
    f.S[0]->f = [&] { return ++k < 3 ? Status::Success : Status::Failure; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Failure);
  }
  // 14. reactive ガード下で分岐が実行中の Parallel: ガードが反転 -> 全分岐を halt
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("ok", 1);
    t.begin(Kind::ReactiveSequence);
      t.leaf("IsPositive", { { "x", "{ok}" } });
      t.begin(Kind::Parallel, -1, 1);
        t.begin(Kind::Sequence); t.leaf("S", {}); t.leaf("S", {}); t.end();
        t.begin(Kind::Timeout, 100000); t.leaf("S", {}); t.end();
      t.end();
    t.end(); t.finalize();
    int k = 0;
    f.S[0]->f = [] { return Status::Success; };
    f.S[1]->f = [&] { return ++k < 100 ? Status::Running : Status::Success; };
    f.S[2]->f = [] { return Status::Running; };
    for (int i = 0; i < 5; i++) CHECK(t.tick() == Status::Running);
    CHECK(f.S[0]->ticks == 1); CHECK(f.S[1]->ticks == 5); CHECK(f.S[2]->ticks == 5);
    t.blackboard().set("ok", -1);
    CHECK(t.tick() == Status::Failure);
    CHECK(f.S[1]->halts == 1); CHECK(f.S[2]->halts == 1);
    t.blackboard().set("ok", 1);
    CHECK(t.tick() == Status::Running);  // 最初からやり直す
    CHECK(f.S[0]->ticks == 2);
  }
  // 15. 深いチェーン: 深さ 50 のリーフが実行中、完了後に次の兄弟が実行される
  {
    Fixture f; TestTree t(f.R);
    for (int i = 0; i < 50; i++) t.begin(Kind::Sequence);
    t.leaf("S", {}); t.leaf("S", {});
    for (int i = 0; i < 50; i++) t.end();
    t.finalize();
    int k = 0;
    f.S[0]->f = [&] { return ++k < 4 ? Status::Running : Status::Success; };
    f.S[1]->f = [] { return Status::Running; };
    for (int i = 0; i < 3; i++) CHECK(t.tick() == Status::Running);
    CHECK(f.S[1]->ticks == 0);
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[0]->ticks == 4); CHECK(f.S[1]->ticks == 1);
    t.halt();
    CHECK(f.S[1]->halts == 1);
  }
  // 16. ネストした reactive: 内側のガードの変化は内側の分岐だけをやり直す
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("a", 1); t.blackboard().set("b", 1);
    t.begin(Kind::ReactiveSequence);
      t.leaf("IsPositive", { { "x", "{a}" } });
      t.begin(Kind::Sequence);
        t.leaf("S", {});
        t.begin(Kind::Fallback);
          t.begin(Kind::ReactiveSequence); t.leaf("IsPositive", { { "x", "{b}" } }); t.leaf("S", {}); t.end();
          t.leaf("S", {});
        t.end();
      t.end();
    t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Success; };
    f.S[1]->f = [] { return Status::Running; };
    f.S[2]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running); CHECK(f.S[1]->ticks == 1);
    CHECK(t.tick() == Status::Running); CHECK(f.S[1]->ticks == 2);
    t.blackboard().set("b", -1);
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[1]->halts == 1); CHECK(f.S[2]->ticks == 1);
    CHECK(f.S[0]->ticks == 1);  // 外側の Sequence はやり直されていない
    t.blackboard().set("a", -1);
    CHECK(t.tick() == Status::Failure);
    CHECK(f.S[2]->halts == 1);
  }
  // 17. Sequence 内の Delay と、実行中の子を囲む Repeat
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Repeat, 2);
      t.begin(Kind::Sequence);
        t.begin(Kind::Delay, 5); t.leaf("S", {}); t.end();
        t.leaf("S", {});
      t.end();
    t.end(); t.finalize();
    int k = 0;
    f.S[0]->f = [] { return Status::Success; };
    f.S[1]->f = [&] { return ++k % 2 ? Status::Running : Status::Success; };
    CHECK(t.tick() == Status::Running);
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    CHECK(t.tick() == Status::Running);  // delay 完了、S0 成功、S1 実行中
    CHECK(t.tick() == Status::Running);  // S1 成功 -> 2周目で再び delay
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Success);
    CHECK(f.S[0]->ticks == 2); CHECK(f.S[1]->ticks == 4);
  }
  // 仮想時計: Delay と Timeout は差し替えた時計で進む
  {
    Fixture f;
    TestTree t(f.R);
    t.begin(Kind::Sequence);
    t.begin(Kind::Delay, 100); t.leaf("S"); t.end();
    t.begin(Kind::Timeout, 50); t.leaf("S"); t.end();
    t.end();
    t.finalize();
    static Clock::time_point vt{};
    t->set_clock([](void*) { return vt; }, nullptr);
    f.S[1]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    vt += std::chrono::milliseconds(99);
    CHECK(t.tick() == Status::Running && f.S[0]->ticks == 0);
    vt += std::chrono::milliseconds(1);
    CHECK(t.tick() == Status::Running && f.S[0]->ticks == 1 && f.S[1]->ticks == 1);
    vt += std::chrono::milliseconds(49);
    CHECK(t.tick() == Status::Running);
    vt += std::chrono::milliseconds(1);
    CHECK(t.tick() == Status::Failure && f.S[1]->halts == 1);
  }
  return report();
}
