#include <kodama/kodama.hpp>
#include <cstdio>
#include <thread>

using namespace kodama;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

// counters
struct Counter : Leaf {
  int* ticks; Status ret;
  Counter(Binder& b) {
    ticks = nullptr; ret = Status::Success; (void)b;
  }
  Status tick(Ctx&) override { if (ticks) ++*ticks; return ret; }
};
struct Script : Leaf {  // programmable leaf for tests
  std::function<Status()> f; std::function<void()> h; int ticks = 0, halts = 0;
  Script(Binder&) {}
  Status tick(Ctx&) override { ticks++; return f(); }
  void halt() override { halts++; if (h) h(); }
};
struct IsPositive : Leaf {  // pure condition
  In<int> x; int evals = 0;
  IsPositive(Binder& b) : x(b.in<int>("x")) { b.set_pure(); }
  Status tick(Ctx&) override { evals++; return *x > 0 ? Status::Success : Status::Failure; }
};
struct Add : Leaf {
  In<int> a; In<int> b2; Out<int> out;
  Add(Binder& b) : a(b.in<int>("a")), b2(b.in<int>("b", 0)), out(b.out<int>("out")) {}
  Status tick(Ctx&) override { out.set(*a + *b2); return Status::Success; }
};

struct Pos { double x, y; };
template <> struct kodama::Parse<Pos> {
  static Pos from(std::string_view s) {
    auto p = s.find(';');
    return { parse_value<double>(s.substr(0, p)), parse_value<double>(s.substr(p + 1)) };
  }
};
struct ReadPos : Leaf {
  In<Pos> p; double* sink;
  ReadPos(Binder& b) : p(b.in<Pos>("p")) {}
  Status tick(Ctx&) override { return p->x == 1.5 && p->y == -2 ? Status::Success : Status::Failure; }
};

Registry reg() {
  Registry r;
  r.add<Script>("S");
  r.add<IsPositive>("IsPositive");
  r.add<Add>("Add");
  r.add<ReadPos>("ReadPos");
  return r;
}
template <class T> T* leaf_at(Tree& t, std::vector<Leaf*>& v, size_t i) { (void)t; return static_cast<T*>(v[i]); }

static void run_all() {
  auto R = reg();
  // capture leaves through a registry hook
  std::vector<Script*> S;
  R.add("S", [&](Binder& b) { auto p = std::make_unique<Script>(b); S.push_back(p.get()); return p; });
  std::vector<IsPositive*> C;
  R.add("IsPositive", [&](Binder& b) { auto p = std::make_unique<IsPositive>(b); C.push_back(p.get()); return p; });

  // 1. Sequence resumes from running child, does not re-tick earlier children
  {
    S.clear(); Tree t;
    t.begin(Kind::Sequence); t.leaf(R, "S", {}); t.leaf(R, "S", {}); t.leaf(R, "S", {}); t.end(); t.finalize();
    int n = 0;
    S[0]->f = [] { return Status::Success; };
    S[1]->f = [&] { return ++n < 3 ? Status::Running : Status::Success; };
    S[2]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Success);
    CHECK(S[0]->ticks == 1); CHECK(S[1]->ticks == 3); CHECK(S[2]->ticks == 1);
    CHECK(t.tick() == Status::Success);  // restarts
    CHECK(S[0]->ticks == 2);
  }
  // 2. ReactiveSequence: condition flips -> running action halted
  {
    S.clear(); C.clear(); Tree t;
    t.blackboard().set("x", 1);
    t.begin(Kind::ReactiveSequence); t.leaf(R, "IsPositive", { { "x", "{x}" } }); t.leaf(R, "S", {}); t.end(); t.finalize();
    S[0]->f = [] { return Status::Running; };
    for (int i = 0; i < 100; i++) CHECK(t.tick() == Status::Running);
    CHECK(C[0]->evals == 1);  // memoized: x never changed
    t.blackboard().set("x", -1);
    CHECK(t.tick() == Status::Failure);
    CHECK(C[0]->evals == 2);
    CHECK(S[0]->halts == 1);
    t.blackboard().set("x", 5);
    CHECK(t.tick() == Status::Running);
    CHECK(C[0]->evals == 3);
  }
  // 3. ReactiveFallback: higher-priority branch preempts running lower one
  {
    S.clear(); C.clear(); Tree t;
    t.blackboard().set("danger", 0);
    t.begin(Kind::ReactiveFallback);
      t.begin(Kind::Sequence); t.leaf(R, "IsPositive", { { "x", "{danger}" } }); t.leaf(R, "S", {}); t.end();
      t.leaf(R, "S", {});
    t.end(); t.finalize();
    S[0]->f = [] { return Status::Running; };  // escape
    S[1]->f = [] { return Status::Running; };  // patrol
    CHECK(t.tick() == Status::Running); CHECK(S[1]->ticks == 1);
    t.blackboard().set("danger", 1);
    CHECK(t.tick() == Status::Running);
    CHECK(S[0]->ticks == 1); CHECK(S[1]->halts == 1);
  }
  // 4. Timeout without threads
  {
    S.clear(); Tree t;
    t.begin(Kind::Timeout, 20); t.leaf(R, "S", {}); t.end(); t.finalize();
    S[0]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(t.tick() == Status::Failure);
    CHECK(S[0]->halts == 1);
    CHECK(S[0]->ticks == 1);  // expired: checked before the child, which is not ticked again
  }
  // 4b. Timeout with msec <= 0 fails without ticking the child
  {
    S.clear(); Tree t;
    t.begin(Kind::Timeout, 0); t.leaf(R, "S", {}); t.end(); t.finalize();
    S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Failure);
    CHECK(S[0]->ticks == 0);
  }
  // 4c. the running path skips the nodes in between
  {
    S.clear(); Tree t;
    t.begin(Kind::Sequence); t.begin(Kind::Inverter); t.begin(Kind::Sequence);
    t.leaf(R, "S", {});
    t.end(); t.end(); t.end(); t.finalize();
    S[0]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.running_path() == std::vector<uint32_t>({ 0, 1, 2, 3 }));
    t.halt();
    CHECK(t.running_path().empty());
    CHECK(S[0]->halts == 1);
  }
  // 5. Repeat / Retry
  {
    S.clear(); Tree t;
    t.begin(Kind::Repeat, 5); t.leaf(R, "S", {}); t.end(); t.finalize();
    S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Success); CHECK(S[0]->ticks == 5);
    S.clear(); Tree u;
    u.begin(Kind::Retry, 3); u.leaf(R, "S", {}); u.end(); u.finalize();
    S[0]->f = [] { return Status::Failure; };
    CHECK(u.tick() == Status::Failure); CHECK(S[0]->ticks == 3);
  }
  // 6. ports: literal / bb / default / custom type / type mismatch / output
  {
    Tree t;
    t.blackboard().set("a", 40);
    t.begin(Kind::Sequence);
      t.leaf(R, "Add", { { "a", "{a}" }, { "b", "2" }, { "out", "{r}" } });
      t.leaf(R, "Add", { { "a", "{r}" }, { "out", "{r2}" } });  // b default 0
      t.leaf(R, "ReadPos", { { "p", "1.5;-2" } });
    t.end(); t.finalize();
    CHECK(t.tick() == Status::Success);
    CHECK(t.blackboard().get<int>("r") == 42);
    CHECK(t.blackboard().get<int>("r2") == 42);
    bool threw = false;
    try { Tree u; u.blackboard().set("a", 1.0); u.leaf(R, "Add", { { "a", "{a}" }, { "out", "{o}" } }); } catch (const Error&) { threw = true; }
    CHECK(threw);  // double slot used as int -> build-time error
    threw = false;
    try { Tree u; u.leaf(R, "Add", { { "a", "x1" }, { "out", "{o}" } }); } catch (const Error&) { threw = true; }
    CHECK(threw);  // bad literal -> build-time error
    threw = false;
    try { Tree u; u.leaf(R, "Nope", {}); } catch (const Error&) { threw = true; }
    CHECK(threw);
  }
  // 7. post() from another thread + wake()
  {
    C.clear(); Tree t;
    t.blackboard().set("x", 0);
    t.leaf(R, "IsPositive", { { "x", "{x}" } }); t.finalize();
    CHECK(t.tick() == Status::Failure);
    std::thread th([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      t.post([](Blackboard& bb) { bb.set("x", 3); });
      t.wake();
    });
    auto t0 = Clock::now();
    bool woke = t.sleep(std::chrono::milliseconds(1000));
    auto dt = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    th.join();
    CHECK(woke); CHECK(dt < 100);
    CHECK(t.tick() == Status::Success);
  }
  // 8. SequenceWithMemory resumes at failed child
  {
    S.clear(); Tree t;
    t.begin(Kind::SequenceWithMemory); t.leaf(R, "S", {}); t.leaf(R, "S", {}); t.end(); t.finalize();
    int k = 0;
    S[0]->f = [] { return Status::Success; };
    S[1]->f = [&] { return ++k < 2 ? Status::Failure : Status::Success; };
    CHECK(t.tick() == Status::Failure);
    CHECK(t.tick() == Status::Success);
    CHECK(S[0]->ticks == 1);
  }
  // 9. Parallel
  {
    S.clear(); Tree t;
    t.begin(Kind::Parallel, -1, 1); t.leaf(R, "S", {}); t.leaf(R, "S", {}); t.end(); t.finalize();
    int k = 0;
    S[0]->f = [] { return Status::Success; };
    S[1]->f = [&] { return ++k < 3 ? Status::Running : Status::Success; };
    CHECK(t.tick() == Status::Running); CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Success);
    CHECK(S[0]->ticks == 1);
  }
  // 10. fast path: action writes the guard's input -> next tick must re-evaluate
  {
    S.clear(); C.clear(); Tree t;
    t.blackboard().set("x", 1);
    auto* slot = t.blackboard().slot<int>("x");
    t.begin(Kind::ReactiveSequence); t.leaf(R, "IsPositive", { { "x", "{x}" } }); t.leaf(R, "S", {}); t.end(); t.finalize();
    int k = 0;
    S[0]->f = [&] { if (++k == 3) { slot->value = -1; slot->bump(); } return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(C[0]->evals == 1);          // skipped on tick 2
    CHECK(t.tick() == Status::Running);  // action flips guard during tick 3
    CHECK(t.tick() == Status::Failure);  // tick 4 sees it
    CHECK(S[0]->halts == 1);
  }
  // 11. tree destruction unregisters watchers from a shared blackboard
  {
    auto bb = std::make_shared<Blackboard>();
    bb->set("x", 1);
    {
      C.clear(); S.clear(); Tree t(bb);
      t.begin(Kind::ReactiveSequence); t.leaf(R, "IsPositive", { { "x", "{x}" } }); t.leaf(R, "S", {}); t.end(); t.finalize();
      CHECK(bb->slot<int>("x")->watchers.size() == 1);
    }
    CHECK(bb->slot<int>("x")->watchers.empty());
    bb->set("x", 2);  // must not touch freed memory (ASan)
  }
  // 12. Delay: Running until the wait is over, then runs the child once
  {
    S.clear(); Tree t;
    t.begin(Kind::Delay, 20); t.leaf(R, "S", {}); t.end(); t.finalize();
    S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Running);
    CHECK(S[0]->ticks == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(t.tick() == Status::Success);
    CHECK(S[0]->ticks == 1);
    CHECK(t.tick() == Status::Running);  // re-entry starts a new wait
    CHECK(S[0]->ticks == 1);
  }
  // 13. KeepRunningUntilFailure
  {
    S.clear(); Tree t;
    t.begin(Kind::KeepRunningUntilFailure); t.leaf(R, "S", {}); t.end(); t.finalize();
    int k = 0;
    S[0]->f = [&] { return ++k < 3 ? Status::Success : Status::Failure; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Failure);
  }
  // 14. Parallel with running branches under a reactive guard: guard flips -> all branches halted
  {
    S.clear(); C.clear(); Tree t;
    t.blackboard().set("ok", 1);
    t.begin(Kind::ReactiveSequence);
      t.leaf(R, "IsPositive", { { "x", "{ok}" } });
      t.begin(Kind::Parallel, -1, 1);
        t.begin(Kind::Sequence); t.leaf(R, "S", {}); t.leaf(R, "S", {}); t.end();
        t.begin(Kind::Timeout, 100000); t.leaf(R, "S", {}); t.end();
      t.end();
    t.end(); t.finalize();
    int k = 0;
    S[0]->f = [] { return Status::Success; };
    S[1]->f = [&] { return ++k < 100 ? Status::Running : Status::Success; };
    S[2]->f = [] { return Status::Running; };
    for (int i = 0; i < 5; i++) CHECK(t.tick() == Status::Running);
    CHECK(S[0]->ticks == 1); CHECK(S[1]->ticks == 5); CHECK(S[2]->ticks == 5);
    t.blackboard().set("ok", -1);
    CHECK(t.tick() == Status::Failure);
    CHECK(S[1]->halts == 1); CHECK(S[2]->halts == 1);
    t.blackboard().set("ok", 1);
    CHECK(t.tick() == Status::Running);  // restarts from scratch
    CHECK(S[0]->ticks == 2);
  }
  // 15. deep chain: running leaf at depth 50, then completes and the next sibling runs
  {
    S.clear(); Tree t;
    for (int i = 0; i < 50; i++) t.begin(Kind::Sequence);
    t.leaf(R, "S", {}); t.leaf(R, "S", {});
    for (int i = 0; i < 50; i++) t.end();
    t.finalize();
    int k = 0;
    S[0]->f = [&] { return ++k < 4 ? Status::Running : Status::Success; };
    S[1]->f = [] { return Status::Running; };
    for (int i = 0; i < 3; i++) CHECK(t.tick() == Status::Running);
    CHECK(S[1]->ticks == 0);
    CHECK(t.tick() == Status::Running);
    CHECK(S[0]->ticks == 4); CHECK(S[1]->ticks == 1);
    t.halt();
    CHECK(S[1]->halts == 1);
  }
  // 16. nested reactive: inner guard change only restarts the inner branch
  {
    S.clear(); C.clear(); Tree t;
    t.blackboard().set("a", 1); t.blackboard().set("b", 1);
    t.begin(Kind::ReactiveSequence);
      t.leaf(R, "IsPositive", { { "x", "{a}" } });
      t.begin(Kind::Sequence);
        t.leaf(R, "S", {});
        t.begin(Kind::Fallback);
          t.begin(Kind::ReactiveSequence); t.leaf(R, "IsPositive", { { "x", "{b}" } }); t.leaf(R, "S", {}); t.end();
          t.leaf(R, "S", {});
        t.end();
      t.end();
    t.end(); t.finalize();
    S[0]->f = [] { return Status::Success; };
    S[1]->f = [] { return Status::Running; };
    S[2]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running); CHECK(S[1]->ticks == 1);
    CHECK(t.tick() == Status::Running); CHECK(S[1]->ticks == 2);
    t.blackboard().set("b", -1);
    CHECK(t.tick() == Status::Running);
    CHECK(S[1]->halts == 1); CHECK(S[2]->ticks == 1);
    CHECK(S[0]->ticks == 1);  // outer sequence was not restarted
    t.blackboard().set("a", -1);
    CHECK(t.tick() == Status::Failure);
    CHECK(S[2]->halts == 1);
  }
  // 17. Delay inside Sequence, Repeat around a running child
  {
    S.clear(); Tree t;
    t.begin(Kind::Repeat, 2);
      t.begin(Kind::Sequence);
        t.begin(Kind::Delay, 5); t.leaf(R, "S", {}); t.end();
        t.leaf(R, "S", {});
      t.end();
    t.end(); t.finalize();
    int k = 0;
    S[0]->f = [] { return Status::Success; };
    S[1]->f = [&] { return ++k % 2 ? Status::Running : Status::Success; };
    CHECK(t.tick() == Status::Running);
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    CHECK(t.tick() == Status::Running);  // delay done, S0 ok, S1 running
    CHECK(t.tick() == Status::Running);  // S1 success -> 2nd cycle, delay again
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Success);
    CHECK(S[0]->ticks == 2); CHECK(S[1]->ticks == 4);
  }
}

int main() {
  run_all();
  std::printf(g_fail ? "%d FAILED\n" : "all tests passed\n", g_fail);
  return g_fail != 0;
}
