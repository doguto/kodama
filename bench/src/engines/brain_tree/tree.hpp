#pragma once
#include <BrainTree.h>

#include <cstdint>
#include <memory>
#include <string>

namespace brain_tree_engine {

// XML を読めないので、trees/ の各ケースと同じ動きのツリーをコードで組み立てる
class Tree {
 public:
  // 組み立てられないケースなら false
  bool build(const std::string& group, const std::string& label, int size);

  void tick() {
    ++tick_;
    tree_.tick();
  }
  void set(const std::string& key, int64_t value) { blackboard_->setInt(key, static_cast<int>(value)); }
  int64_t get(const std::string& key) { return blackboard_->getInt(key); }

 private:
  BrainTree::Blackboard::Ptr blackboard_ = std::make_shared<BrainTree::Blackboard>();
  BrainTree::BehaviorTree tree_;
  uint64_t tick_ = 0;
};

}  // namespace brain_tree_engine
