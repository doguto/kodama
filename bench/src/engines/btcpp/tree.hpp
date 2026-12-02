#pragma once
#include <behaviortree_cpp/blackboard.h>
#include <behaviortree_cpp/bt_factory.h>

#include <cstdint>
#include <string>
#include <vector>

#include "common/tree_spec.hpp"

namespace btcpp_engine {

// シナリオから組み立てた構造を XML に書き出し、BT.CPP のツリーを作る
class Tree {
 public:
  void set(const std::string& key, int value) { blackboard_->set(key, value); }
  void begin(Control control, int32_t parameter = 0);
  void end();
  void leaf(const std::string& type, const Attributes& attributes = {});
  void finalize();
  void tick() { tree_.tickExactlyOnce(); }
  BT::Blackboard& blackboard() { return *blackboard_; }

 private:
  std::string xml_;
  std::vector<std::string> open_;
  BT::Blackboard::Ptr blackboard_ = BT::Blackboard::create();
  BT::Tree tree_;
};

}  // namespace btcpp_engine
