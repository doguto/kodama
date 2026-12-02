#pragma once
#include <kodama/blackboard/blackboard.hpp>
#include <kodama/tree.hpp>
#include <kodama/tree/builder.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "common/tree_spec.hpp"

namespace kodama_engine {

// シナリオから組み立てた構造を TreeBuilder に渡し、kodama のツリーを作る
class Tree {
 public:
  void set(const std::string& key, int value) { blackboard_->set(key, value); }
  void begin(Control control, int32_t parameter = 0);
  void end() { builder_.end(); }
  void leaf(const std::string& type, const Attributes& attributes = {}) { builder_.leaf(type, attributes); }
  void finalize();
  void tick() { tree_->tick(); }
  kodama::Blackboard& blackboard() { return *blackboard_; }
  std::size_t size() const { return tree_->size(); }

 private:
  kodama::TreeBuilder builder_;
  std::shared_ptr<kodama::Blackboard> blackboard_ = std::make_shared<kodama::Blackboard>();
  std::unique_ptr<kodama::Tree> tree_;
};

}  // namespace kodama_engine
