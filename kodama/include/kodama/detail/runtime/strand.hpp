#pragma once
#include <cstdint>
#include <vector>

#include "kodama/core/status.hpp"

namespace kodama {

class Tree;

// 実行中のノードの stack。path の先頭が根側で、back() が次に tick される。
// メインに1本、Parallel の子ごとに1本、独自デコレータごとに1本ある
class Strand {
 public:
  explicit Strand(Tree& tree);

  // 次の tick() の最初に root を積んで入る。入る前に検査されないよう、ここでは積まない
  void start(uint32_t root);

  Status tick();

  void halt();

  bool is_running() const;
  const std::vector<uint32_t>& path() const { return path_; }

 private:
  void push(uint32_t index);
  void pop();

  // 位置 length より上を、先端から halt して外す
  void truncate(size_t length);

  Tree& tree_;
  std::vector<uint32_t> path_;

  // CheckpointNode（Timeout・While）の path_ 内の位置
  std::vector<uint32_t> checkpoints_;

  // start() されてまだ積んでいない根。無ければ UINT32_MAX
  uint32_t pending_root_ = UINT32_MAX;
};

}  // namespace kodama
