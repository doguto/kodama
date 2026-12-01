// post() from other threads and sleep() / wake().
#include <chrono>
#include <thread>

#include "helpers.hpp"

using namespace test;

int main() {
  // 7. post() from another thread + wake()
  {
    Fixture f; TestTree t(f.R);
    t.blackboard().set("x", 0);
    t.leaf("IsPositive", { { "x", "{x}" } }); t.finalize();
    CHECK(t.tick() == Status::Failure);
    std::thread th([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      t->post([](Blackboard& bb) { bb.set("x", 3); });
      t->wake();
    });
    auto t0 = Clock::now();
    bool woke = t->sleep(std::chrono::milliseconds(1000));
    auto dt = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    th.join();
    CHECK(woke); CHECK(dt < 100);
    CHECK(t.tick() == Status::Success);
  }
  // wake() before sleep() is not lost: the next sleep returns at once
  {
    Fixture f; TestTree t(f.R);
    t.leaf("S"); t.finalize();
    t->wake();
    auto t0 = Clock::now();
    CHECK(t->sleep(std::chrono::milliseconds(1000)));
    const double waited_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    CHECK(waited_ms < 100);
    CHECK(!t->sleep(std::chrono::milliseconds(5)));  // and is consumed
  }
  return report();
}
