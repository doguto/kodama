#include <kodama/kodama.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "nodes.hpp"
#include "commands.hpp"

using namespace kodama;
using std::chrono::milliseconds;

namespace {

// 実機と外の世界の代わり。電池とコンベアの物はこのスレッドだけが持ち、観測を post で木に送る。
// 木からの指令は Commands で受け取る
void run_simulator(Tree& tree, const Commands& commands, const std::atomic<bool>& stop) {
  double battery = 1.0;
  bool item_present = false;
  uint32_t grasps = 0;

  for (int cycle = 1; !stop; cycle++) {
    std::this_thread::sleep_for(milliseconds(50));

    battery = std::clamp(battery + (commands.charging ? 0.06 : -0.02), 0.0, 1.0);

    // 掴まれた物はコンベアから無くなる
    const uint32_t current_grasps = commands.grasps;
    if (current_grasps != grasps) {
      grasps = current_grasps;
      item_present = false;
    }
    if (cycle % 10 == 0) item_present = true;

    tree.post<double>("battery", battery);
    tree.post<bool>("item_visible", item_present);
    tree.wake();
  }
}

}  // namespace

int main() {
  const int64_t goal = 5;

  Commands commands;

  TreeBuilder builder;
  builder.register_condition<IsBatteryLow>("IsBatteryLow");
  builder.register_node<MoveTo>("MoveTo");
  builder.register_node<WaitForItem>("WaitForItem");
  builder.register_node<Grasp>("Grasp", std::ref(commands));
  builder.register_node<Charge>("Charge", std::ref(commands));

  // ツリーごとにファイルを分け、まとめて渡す。SubTree はファイルをまたいで引ける
  const std::vector<std::string> paths = {"trees/main.xml", "trees/pick_up.xml", "trees/recharge.xml"};
  std::vector<std::string> texts;
  for (const std::string& path : paths) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    texts.push_back(text.str());
  }

  std::vector<TreeSource> sources;
  for (size_t index = 0; index < paths.size(); index++) sources.push_back({texts[index], paths[index]});
  auto tree_pointer = builder.build(sources, "Main");
  Tree& tree = *tree_pointer;
  Blackboard& black_board = tree.blackboard();

  std::atomic<bool> stop{false};
  std::thread simulator([&] { run_simulator(tree, commands, stop); });

  while (black_board.get<int64_t>("delivered") < goal) {
    if (tree.tick() != Status::Running) tree.initialize();
    tree.sleep(milliseconds(1));
  }
  std::cout << "delivered " << goal << " items" << std::endl;

  stop = true;
  simulator.join();
  tree.halt();
}
