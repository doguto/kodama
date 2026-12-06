#include <chrono>
#include <thread>

#include "helpers.hpp"

using namespace test;

int main() {
  // 他スレッドからの post() + wake()
  {
    Fixture fixture;
    TestTree tree(fixture);
    tree.blackboard().set("x", 0);
    tree.begin("If", { { "if", "IsPositive(x: x)" }, { "else", "Failure" } });
      tree.leaf("AlwaysSuccess");
    tree.end();
    tree.finalize();

    CHECK(tree.tick() == Status::Failure);

    std::thread thread([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      tree->post([](Blackboard& blackboard) { blackboard.set("x", 3); });
      tree->wake();
    });

    auto started_at = Clock::now();
    bool woke = tree->sleep(std::chrono::milliseconds(1000));
    auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - started_at).count();
    thread.join();

    CHECK(woke);
    CHECK(elapsed < 100);
    tree->initialize();
    CHECK(tree.tick() == Status::Success);
  }

  // sleep() 前の wake() は失われず、次の sleep は即座に戻る
  {
    Fixture fixture;
    TestTree tree(fixture);
    tree.leaf("S");
    tree.finalize();

    tree->wake();
    auto started_at = Clock::now();
    CHECK(tree->sleep(std::chrono::milliseconds(1000)));
    const double waited_milliseconds = std::chrono::duration<double, std::milli>(Clock::now() - started_at).count();
    CHECK(waited_milliseconds < 100);

    // 一度の wake は一度の sleep で消費される
    CHECK(!tree->sleep(std::chrono::milliseconds(5)));
  }

  return report();
}
