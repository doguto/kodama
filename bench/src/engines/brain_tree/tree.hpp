#pragma once
#include <BrainTree.h>

#include <cstdint>
#include <memory>
#include <string>

#include "common/contest.hpp"

namespace brain_tree_engine {

// XML を読めないので、trees/ の各ケースと同じ動きのツリーをコードで組み立てる
class Tree {
 public:
  // 組み立てられないケースなら false
  bool build(const std::string& group, const std::string& label, int size);

  // 根が終わったら true
  bool tick() {
    ++tick_;
    return tree_.tick() != BrainTree::Node::Status::Running;
  }
  void set(const std::string& key, int64_t value) { blackboard_->setInt(key, static_cast<int>(value)); }
  int64_t get(const std::string& key) { return blackboard_->getInt(key); }

 private:
  BrainTree::Node::Ptr build_contest(const ::contest::Spec& spec);

  BrainTree::Blackboard::Ptr blackboard_ = std::make_shared<BrainTree::Blackboard>();
  BrainTree::BehaviorTree tree_;
  uint64_t tick_ = 0;
};

}  // namespace brain_tree_engine
