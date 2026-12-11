#pragma once
#include <kodama/blackboard/blackboard.hpp>
#include <kodama/tree.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "common/variables.hpp"

namespace kodama_engine {

// trees/kodama/<file>.xml から id のツリーを作る. optimize が false なら最適化を切る.
// sync が false なら、独自ロボコンのすぐ終わる計算（Compute）を SyncAction ではなく Action にする
class Tree {
 public:
  Tree(const std::string& file, const std::string& id, bool optimize = true, bool sync = true);

  // 根が終わったら true を返し、次の tick に最初からやり直す
  bool tick() {
    if (tree_->tick() == kodama::Status::Running) return false;
    tree_->initialize();
    return true;
  }
  void set(const std::string& key, int64_t value) { blackboard_->set(key, value); }
  int64_t get(const std::string& key) const { return blackboard_->get<int64_t>(key); }
  std::size_t size() const { return tree_->size(); }

  // XML の変数と、その初期値
  const Variables& variables() const { return variables_; }

 private:
  std::shared_ptr<kodama::Blackboard> blackboard_ = std::make_shared<kodama::Blackboard>();
  std::unique_ptr<kodama::Tree> tree_;
  Variables variables_;
};

}  // namespace kodama_engine
