#pragma once
#include <behaviortree_cpp/blackboard.h>
#include <behaviortree_cpp/bt_factory.h>

#include <cstdint>
#include <string>
#include <vector>

#include "common/tree_spec.hpp"

namespace bt {

// シナリオから組み立てた構造を XML に書き出し、BT.CPP のツリーを作る
class Tree {
 public:
  void set(const std::string& key, int v) { bb_->set(key, v); }
  void begin(Control c, int32_t param = 0);
  void end();
  void leaf(const std::string& type, const Attrs& attrs = {});
  void finalize();
  void tick() { tree_.tickExactlyOnce(); }
  BT::Blackboard& blackboard() { return *bb_; }

 private:
  std::string xml_;
  std::vector<std::string> open_;
  BT::Blackboard::Ptr bb_ = BT::Blackboard::create();
  BT::Tree tree_;
};

}  // namespace bt
