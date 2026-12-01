#pragma once
#include <kodama/blackboard/blackboard.hpp>
#include <kodama/tree.hpp>
#include <kodama/tree/builder.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "common/tree_spec.hpp"

namespace kd {

// シナリオから組み立てた構造を TreeBuilder に渡し、kodama のツリーを作る
class Tree {
 public:
  void set(const std::string& key, int v) { bb_->set(key, v); }
  void begin(Control c, int32_t param = 0);
  void end() { builder_.end(); }
  void leaf(const std::string& type, const Attrs& attrs = {}) { builder_.leaf(type, attrs); }
  void finalize();
  void tick() { tree_->tick(); }
  kodama::Blackboard& blackboard() { return *bb_; }
  std::size_t size() const { return tree_->size(); }

 private:
  kodama::TreeBuilder builder_;
  std::shared_ptr<kodama::Blackboard> bb_ = std::make_shared<kodama::Blackboard>();
  std::unique_ptr<kodama::Tree> tree_;
};

}  // namespace kd
