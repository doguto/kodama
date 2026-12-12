#include "engines/brain_tree/scenarios.hpp"

#include <BrainTree.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "engines/brain_tree/nodes/increment.hpp"
#include "engines/brain_tree/nodes/is_battery_low.hpp"
#include "engines/brain_tree/nodes/parallel_all.hpp"
#include "engines/brain_tree/nodes/reactive_sequence.hpp"
#include "engines/brain_tree/nodes/restart_after_interruption.hpp"
#include "engines/brain_tree/nodes/retry.hpp"
#include "engines/brain_tree/robot/aim.hpp"
#include "engines/brain_tree/robot/blackboard_nodes.hpp"
#include "engines/brain_tree/robot/charge.hpp"
#include "engines/brain_tree/robot/detect.hpp"
#include "engines/brain_tree/robot/gripper.hpp"
#include "engines/brain_tree/robot/navigate_to.hpp"
#include "engines/brain_tree/robot/wait_for.hpp"
#include "scenarios/run.hpp"

// BrainTree の Sequence・Selector は Running の子から再開する. 毎 tick 条件から評価し直すのは自前の ReactiveSequence
// （kodama の While、BT.CPP の ReactiveSequence に当たる）. BrainTree には halt がないので、中断されうる Sequence・Selector は
// RestartAfterInterruption で包み、入り直したら最初の子からやり直す
namespace brain_tree_engine {
namespace {

using namespace robot;
using Node = BrainTree::Node::Ptr;

// ロボットの葉と合成ノードを作る
struct Trees {
  BrainTree::Blackboard::Ptr bb;
  scenario::Robot& robot;
  const uint64_t* tick;

  template <class Composite, class... Arguments>
  Node composite(std::initializer_list<Node> children, Arguments... arguments) const {
    auto node = std::make_shared<Composite>(arguments...);
    for (const Node& child : children) node->addChild(child);
    return node;
  }
  Node sequence(std::initializer_list<Node> children) const { return composite<RestartAfterInterruption<BrainTree::Sequence>>(children, tick); }
  Node selector(std::initializer_list<Node> children) const { return composite<RestartAfterInterruption<BrainTree::Selector>>(children, tick); }
  Node parallel(std::initializer_list<Node> children) const { return composite<RestartAfterInterruption<ParallelAll>>(children, tick); }
  Node guard(Node condition, Node body) const { return composite<ReactiveSequence>({ std::move(condition), std::move(body) }); }

  // 止まらずに回り続ける. BrainTree の Repeater は子が終わっても（失敗しても）次の tick にまた tick する
  Node forever(Node child) const {
    auto node = std::make_shared<BrainTree::Repeater>();
    node->setChild(std::move(child));
    return node;
  }

  Node retry(int attempts, Node child) const {
    auto node = std::make_shared<Retry>(attempts, tick);
    node->setChild(std::move(child));
    return node;
  }
  Node is_not_battery_low(int threshold) const {
    auto node = std::make_shared<BrainTree::Inverter>();
    node->setChild(std::make_shared<IsBatteryLow>(bb, threshold));
    return node;
  }

  Node navigate_to(const std::string& goal) const { return std::make_shared<NavigateTo>(bb, robot, tick, goal); }
  Node line_trace(const std::string& goal) const { return std::make_shared<LineTrace>(bb, robot, tick, goal); }
  Node aim() const { return std::make_shared<Aim>(bb, robot, tick); }
  Node move_arm(const std::string& pose) const { return std::make_shared<MoveArm>(bb, robot, tick, pose); }
  Node wait_for(const std::string& signal) const { return std::make_shared<WaitFor>(bb, signal); }
  Node charge(int target) const { return std::make_shared<Charge>(bb, robot, target); }
  Node grasp() const { return std::make_shared<Grasp>(robot); }
  Node release() const { return std::make_shared<Release>(robot); }
  Node shoot() const { return std::make_shared<Shoot>(robot); }
  Node detect_target() const { return std::make_shared<DetectTarget>(bb, robot); }
  Node detect_color() const { return std::make_shared<DetectColor>(bb, robot); }
  Node is_bool(const std::string& key, bool value) const { return std::make_shared<IsBool>(bb, key, value); }
  Node is_less(const std::string& key, int limit) const { return std::make_shared<IsLess>(bb, key, limit); }
  Node is_string(const std::string& key, const std::string& value) const { return std::make_shared<IsString>(bb, key, value); }
  Node set_bool(const std::string& key, bool value) const { return std::make_shared<SetBool>(bb, key, value); }
  Node set_int(const std::string& key, int value) const { return std::make_shared<SetInt>(bb, key, value); }

  Node shooter() const {
    return forever(guard(is_bool("emergency", false), sequence({ wait_for("loaded"), detect_target(), aim(), shoot() })));
  }

  // 次のチェックポイントまでライントレースし、信号が青になるのを待つ
  Node leg(const std::string& checkpoint) const { return sequence({ line_trace(checkpoint), wait_for("green") }); }

  Node relay() const {
    return forever(guard(is_bool("time_up", false),
                 sequence({
                     navigate_to("start"),
                     wait_for("baton"),
                     retry(3, grasp()),
                     leg("checkpoint1"),
                     leg("checkpoint2"),
                     leg("checkpoint3"),
                     line_trace("goal"),
                     release(),
                 })));
  }

  // ゾーンへ行き、玉があれば拾ってゴールに置く
  Node collect(const std::string& zone, const std::string& ball) const {
    return sequence({
        navigate_to(zone),
        selector({
            is_bool(ball, false),
            sequence({ retry(3, grasp()), set_bool(ball, false), navigate_to("goal"), release() }),
        }),
    });
  }

  Node recharge() const { return sequence({ navigate_to("dock"), charge(90) }); }

  Node collector() const {
    return forever(selector({
        guard(is_not_battery_low(30),
              sequence({ collect("zone_a", "ball_a"), collect("zone_b", "ball_b"), collect("zone_c", "ball_c"), collect("zone_d", "ball_d") })),
        recharge(),
    }));
  }

  // 箱へ運んで入れる. 満杯なら取り替えてから入れる. 箱へ向かう移動とアームの姿勢合わせは同時に行う
  Node place(const std::string& bin, const std::string& count) const {
    return sequence({
        parallel({ navigate_to(bin), move_arm("place") }),
        selector({ is_less(count, 8), sequence({ navigate_to("bin_storage"), navigate_to(bin), set_int(count, 0) }) }),
        release(),
        std::make_shared<Increment>(bb, count),
    });
  }

  Node sorter() const {
    return forever(guard(is_bool("emergency", false),
                 sequence({
                     navigate_to("feeder"),
                     wait_for("block"),
                     retry(3, grasp()),
                     detect_color(),
                     selector({
                         sequence({ is_string("color", "red"), place("red_bin", "red_count") }),
                         sequence({ is_string("color", "green"), place("green_bin", "green_count") }),
                         sequence({ is_string("color", "blue"), place("blue_bin", "blue_count") }),
                         place("yellow_bin", "yellow_count"),
                     }),
                 })));
  }

  // 自動フェーズ. 決まったルートで2球撃つ
  Node autonomous() const {
    return sequence({
        navigate_to("auto_spot_1"),
        detect_target(),
        aim(),
        shoot(),
        navigate_to("auto_ball"),
        retry(3, grasp()),
        navigate_to("auto_spot_2"),
        detect_target(),
        aim(),
        shoot(),
        set_bool("auto_done", true),
    });
  }

  // ゾーンへライントレースし、玉を拾う
  Node pick_up(const std::string& zone, const std::string& ball) const {
    return sequence({ line_trace(zone), retry(3, grasp()), set_bool(ball, false) });
  }

  // 射撃位置へ行き、光っている的に撃つ
  Node score() const { return sequence({ line_trace("shooting_spot"), detect_target(), aim(), shoot() }); }

  // 手動時間. 玉のあるゾーンへ行って拾い、撃つ. 玉がなければ中央で待つ. 電池が減ったら充電する
  Node teleop() const {
    auto zones = std::make_shared<RestartAfterInterruption<BrainTree::Selector>>(tick);
    for (int zone = 1; zone <= 6; zone++) {
      const std::string ball = "ball_" + std::to_string(zone);
      zones->addChild(sequence({ is_bool(ball, true), pick_up("zone_" + std::to_string(zone), ball) }));
    }
    return guard(is_string("phase", "teleop"),
                 selector({
                     guard(is_not_battery_low(30), selector({ sequence({ zones, score() }), navigate_to("center") })),
                     recharge(),
                 }));
  }

  Node match() const {
    return forever(guard(is_bool("emergency", false),
                 selector({
                     sequence({ is_string("phase", "setup"), set_bool("auto_done", false), set_bool("parked", false) }),
                     sequence({ is_string("phase", "auto"), selector({ is_bool("auto_done", true), autonomous() }) }),
                     sequence({ is_string("phase", "endgame"),
                                selector({ is_bool("parked", true), sequence({ line_trace("park"), set_bool("parked", true) }) }) }),
                     teleop(),
                 })));
  }
};

}  // namespace

Latency run_scenario(scenario::Rule rule) {
  const char* name = scenario::rule_names[static_cast<int>(rule)];
  scenario::Robot robot(rule);
  auto blackboard = std::make_shared<BrainTree::Blackboard>();
  blackboard->setInt("battery", 100);
  uint64_t tick = 0;

  const Trees trees{ blackboard, robot, &tick };
  BrainTree::BehaviorTree tree;
  switch (rule) {
    case scenario::Rule::Shooter: tree.setRoot(trees.shooter()); break;
    case scenario::Rule::Relay: tree.setRoot(trees.relay()); break;
    case scenario::Rule::Collector: tree.setRoot(trees.collector()); break;
    case scenario::Rule::Sorter: tree.setRoot(trees.sorter()); break;
    case scenario::Rule::Match: tree.setRoot(trees.match()); break;
  }

  return scenario::run(
      name, "brain_tree", robot,
      [&] {
        ++tick;
        tree.tick();
      },
      // 購読コールバックからブラックボードに書く
      [&](const std::vector<scenario::Reading>& readings) {
        for (const scenario::Reading& reading : readings) {
          if (reading.text) {
            blackboard->setString(reading.key, reading.text);
          } else if (reading.is_bool) {
            blackboard->setBool(reading.key, reading.value != 0);
          } else {
            blackboard->setInt(reading.key, static_cast<int>(reading.value));
          }
        }
      });
}

}  // namespace brain_tree_engine
