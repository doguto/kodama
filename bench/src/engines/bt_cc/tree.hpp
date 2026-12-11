#pragma once
#include <bt.h>

#include <cstdint>
#include <functional>
#include <string>

#include "common/contest.hpp"
#include "common/world.hpp"

namespace bt_cc_engine {

// XML を読めないので、trees/ の各ケースと同じ動きのツリーをコードで組み立てる
class Tree {
 public:
  Tree() { context_.data = &world_; }

  // 組み立てられないケースなら false
  bool build(const std::string& group, const std::string& label, int size);

  // 根が終わったら true
  bool tick() {
    ++context_.seq;
    return root_.Tick(context_) != bt::Status::RUNNING;
  }
  void set(const std::string& key, int64_t value) { world_[world_.index(key)] = value; }
  int64_t get(const std::string& key) { return world_[world_.index(key)]; }

 private:
  void build_contest(const ::contest::Spec& spec, const std::function<bt::Tree&(int)>& at);

  World world_;
  bt::Tree root_;
  bt::DynamicTreeBlob blob_;
  bt::Context context_;
};

}  // namespace bt_cc_engine
