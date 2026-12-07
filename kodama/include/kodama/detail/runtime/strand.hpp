#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/core/status.hpp"

namespace kodama {

class Tree;
class Node;

// 実行中のノードの stack。path の先頭が根側で、back() が次に tick される。
// メインに1本と、Parallel の子ごとに1本ある
class Strand {
 public:
  explicit Strand(Tree& tree);

  // 次の tick() の最初に root を積んで入る。入る前に検査されないよう、ここでは積まない
  void start(uint32_t root);

  Status tick();

  void halt();

  bool is_running() const;

  // 積まれているノードの添字。根側が先頭
  std::vector<uint32_t> path() const;

 private:
  void push(Node* node);
  void pop();

  // 位置 length より上を、先端から halt して外す
  void truncate(size_t length);

  Tree& tree_;

  // 積まれているノード。容量は根から葉までの最長チェーンで、tick 中は確保も容量の確認もしない
  std::unique_ptr<Node*[]> path_;
  uint32_t path_size_ = 0;

  // check するノード（Timeout・While など）の path_ 内の位置
  std::unique_ptr<uint32_t[]> checkpoints_;
  uint32_t checkpoint_count_ = 0;

  // start() されてまだ積んでいない根。無ければ UINT32_MAX
  uint32_t pending_root_ = UINT32_MAX;
};

}  // namespace kodama
