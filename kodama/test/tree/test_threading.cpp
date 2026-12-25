#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "support/helpers.hpp"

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
      tree->post<int>("x", 3);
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

  // 複数のスレッドから post しても失われず、同じスレッドから送ったものは送った順に反映される
  {
    Fixture fixture;
    TestTree tree(fixture);
    tree.leaf("S");
    tree.finalize();
    fixture.scripts[0]->behavior = [] { return Status::Running; };

    constexpr int thread_count = 4;
    constexpr int64_t post_count = 100000;
    for (int index = 0; index < thread_count; ++index) tree.blackboard().set<int64_t>("k" + std::to_string(index), -1);

    std::atomic<int> finished{0};
    std::vector<std::thread> threads;
    for (int index = 0; index < thread_count; ++index) {
      threads.emplace_back([&, index] {
        const std::string key = "k" + std::to_string(index);
        for (int64_t value = 0; value < post_count; ++value) tree->post<int64_t>(key, value);
        ++finished;
      });
    }

    bool ordered = true;
    std::vector<int64_t> previous(thread_count, -1);
    auto observe = [&] {
      for (int index = 0; index < thread_count; ++index) {
        const int64_t now = tree.blackboard().get<int64_t>("k" + std::to_string(index));
        if (now < previous[index]) ordered = false;
        previous[index] = now;
      }
    };
    while (finished.load() < thread_count) {
      tree.tick();
      observe();
    }
    for (auto& thread : threads) thread.join();
    tree.tick();
    observe();

    CHECK(ordered);
    for (int index = 0; index < thread_count; ++index) CHECK(previous[index] == post_count - 1);
  }

  // 型が合わない post は tick の中で例外になり、残りは捨てられる
  {
    Fixture fixture;
    TestTree tree(fixture);
    tree.leaf("S");
    tree.finalize();
    fixture.scripts[0]->behavior = [] { return Status::Running; };
    tree.blackboard().set<int64_t>("a", 0);
    tree.blackboard().set<int64_t>("b", 0);

    tree->post<int64_t>("a", 1);
    tree->post<double>("a", 2.0);
    tree->post<int64_t>("b", 3);
    bool thrown = false;
    try {
      tree.tick();
    } catch (const std::exception&) {
      thrown = true;
    }
    CHECK(thrown);
    CHECK(tree.blackboard().get<int64_t>("a") == 1);
    CHECK(tree.blackboard().get<int64_t>("b") == 0);
  }

  // ムーブしかできない型も送れる
  {
    Fixture fixture;
    TestTree tree(fixture);
    tree.leaf("S");
    tree.finalize();
    fixture.scripts[0]->behavior = [] { return Status::Running; };
    tree.blackboard().set<std::unique_ptr<int>>("p", nullptr);

    tree->post<std::unique_ptr<int>>("p", std::make_unique<int>(5));
    tree.tick();
    CHECK(tree.blackboard().get<std::unique_ptr<int>>("p") && *tree.blackboard().get<std::unique_ptr<int>>("p") == 5);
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
