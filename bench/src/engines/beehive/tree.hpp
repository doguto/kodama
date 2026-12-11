#pragma once
#include <beehive/beehive.hpp>

#include <cstdint>
#include <functional>
#include <string>

#include "common/contest.hpp"
#include "common/world.hpp"

namespace beehive_engine {

// XML を読めないので、trees/ の各ケースと同じ動きのツリーをコードで組み立てる.
// beehive は再開位置を一番外側の合成ノードの分しか持たず、入れ子の Sequence を途中から再開できない.
// 毎 tick 確かめる条件は、README の勧めどおり別のツリーに分けて毎 tick 先に回す
class Tree {
 public:
  // 組み立てられないケースなら false
  bool build(const std::string& group, const std::string& label, int size);

  // 根が終わったら true
  bool tick() {
    ++world_.tick;
    return tick_() != beehive::Status::RUNNING;
  }
  void set(const std::string& key, int64_t value) { world_[world_.index(key)] = value; }
  int64_t get(const std::string& key) { return world_[world_.index(key)]; }

 private:
  bool build_contest(const contest::Spec& spec);

  World world_;
  std::function<beehive::Status()> tick_;
};

}  // namespace beehive_engine
