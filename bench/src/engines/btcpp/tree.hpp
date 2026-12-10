#pragma once
#include <behaviortree_cpp/blackboard.h>
#include <behaviortree_cpp/bt_factory.h>

#include <cstdint>
#include <string>

#include "common/variables.hpp"

namespace btcpp_engine {

// trees/btcpp/<file>.xml から id のツリーを作る。
// BT.CPP の XML には変数の宣言がないので、初期値は kodama 側の <Variable> から受け取る
class Tree {
 public:
  Tree(const std::string& file, const std::string& id, const Variables& variables);

  // 根が終わったら true. 終わったツリーは次の tick に最初からやり直す
  bool tick() { return tree_.tickExactlyOnce() != BT::NodeStatus::RUNNING; }
  void set(const std::string& key, int64_t value) { blackboard_->set(key, value); }
  int64_t get(const std::string& key) const { return blackboard_->get<int64_t>(key); }

 private:
  BT::BehaviorTreeFactory factory_;
  BT::Blackboard::Ptr blackboard_ = BT::Blackboard::create();
  BT::Tree tree_;
};

}  // namespace btcpp_engine
