// Behaviour of the built-in nodes and of the running-path execution.
#include <chrono>
#include <thread>

#include "helpers.hpp"

using namespace test;

int main() {
  // 1. Sequence resumes from running child, does not re-tick earlier children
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
    CHECK(t.tick() == Status::Success);  // restarts
    CHECK(f.S[0]->ticks == 2);
  }
  // 2. ReactiveSequence: condition flips -> running action halted
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("x", 1);
    t.begin(Kind::ReactiveSequence); t.leaf("IsPositive", { { "x", "{x}" } }); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Running; };
    for (int i = 0; i < 100; i++) CHECK(t.tick() == Status::Running);
    CHECK(f.C[0]->evals == 1);  // memoized: x never changed
    t.blackboard().set("x", -1);
    CHECK(t.tick() == Status::Failure);
    CHECK(f.C[0]->evals == 2);
    CHECK(f.S[0]->halts == 1);
    t.blackboard().set("x", 5);
    CHECK(t.tick() == Status::Running);
    CHECK(f.C[0]->evals == 3);
  }
  // 3. ReactiveFallback: higher-priority branch preempts running lower one
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("danger", 0);
    t.begin(Kind::ReactiveFallback);
      t.begin(Kind::Sequence); t.leaf("IsPositive", { { "x", "{danger}" } }); t.leaf("S", {}); t.end();
      t.leaf("S", {});
    t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Running; };  // escape
    f.S[1]->f = [] { return Status::Running; };  // patrol
    CHECK(t.tick() == Status::Running); CHECK(f.S[1]->ticks == 1);
    t.blackboard().set("danger", 1);
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[0]->ticks == 1); CHECK(f.S[1]->halts == 1);
  }
  // 4. Timeout without threads
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Timeout, 20); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(t.tick() == Status::Failure);
    CHECK(f.S[0]->halts == 1);
    CHECK(f.S[0]->ticks == 1);  // expired: checked before the child, which is not ticked again
  }
  // 4b. Timeout with msec <= 0 fails without ticking the child
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Timeout, 0); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Failure);
    CHECK(f.S[0]->ticks == 0);
  }
  // 4c. the running path skips the nodes in between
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
  // 8. SequenceWithMemory resumes at failed child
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
  // 10. fast path: action writes the guard's input -> next tick must re-evaluate
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("x", 1);
    auto* slot = t.blackboard().slot<int>("x");
    t.begin(Kind::ReactiveSequence); t.leaf("IsPositive", { { "x", "{x}" } }); t.leaf("S", {}); t.end(); t.finalize();
    int k = 0;
    f.S[0]->f = [&] { if (++k == 3) { slot->value = -1; slot->bump(); } return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(f.C[0]->evals == 1);          // skipped on tick 2
    CHECK(t.tick() == Status::Running);  // action flips guard during tick 3
    CHECK(t.tick() == Status::Failure);  // tick 4 sees it
    CHECK(f.S[0]->halts == 1);
  }
  // 12. Delay: Running until the wait is over, then runs the child once
  {
    Fixture f; TestTree t(f.R);
    t.begin(Kind::Delay, 20); t.leaf("S", {}); t.end(); t.finalize();
    f.S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Running);
    CHECK(f.S[0]->ticks == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(t.tick() == Status::Success);
    CHECK(f.S[0]->ticks == 1);
    CHECK(t.tick() == Status::Running);  // re-entry starts a new wait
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
  // 14. Parallel with running branches under a reactive guard: guard flips -> all branches halted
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
    CHECK(t.tick() == Status::Running);  // restarts from scratch
    CHECK(f.S[0]->ticks == 2);
  }
  // 15. deep chain: running leaf at depth 50, then completes and the next sibling runs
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
  // 16. nested reactive: inner guard change only restarts the inner branch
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
    CHECK(f.S[0]->ticks == 1);  // outer sequence was not restarted
    t.blackboard().set("a", -1);
    CHECK(t.tick() == Status::Failure);
    CHECK(f.S[2]->halts == 1);
  }
  // 17. Delay inside Sequence, Repeat around a running child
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
    CHECK(t.tick() == Status::Running);  // delay done, S0 ok, S1 running
    CHECK(t.tick() == Status::Running);  // S1 success -> 2nd cycle, delay again
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Success);
    CHECK(f.S[0]->ticks == 2); CHECK(f.S[1]->ticks == 4);
  }
  return report();
}
