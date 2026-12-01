// 他スレッドからの post() と sleep() / wake()。
#include <chrono>
#include <thread>

#include "helpers.hpp"

using namespace test;

int main() {
  // 7. 他スレッドからの post() + wake()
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
  // sleep() 前の wake() は失われず、次の sleep は即座に戻る
  {
    Fixture f; TestTree t(f.R);
    t.leaf("S"); t.finalize();
    t->wake();
    auto t0 = Clock::now();
    CHECK(t->sleep(std::chrono::milliseconds(1000)));
    const double waited_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    CHECK(waited_ms < 100);
    CHECK(!t->sleep(std::chrono::milliseconds(5)));  // そして消費される
  }
  return report();
}
