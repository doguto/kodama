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
  Strand(Tree& tree, uint32_t root);

  // root を積む。tick() はしない
  void start();

  // 積まれている先端から 1 tick 進める。running() でなければ呼ばない
  //   1. need_check なノードを根に近い順に tick() して検査する
  //   2. 検査が通れば先端を tick() する
  //   3. 子を返されたら積んで tick() し、終わったら pop して親の next() に結果を渡す。Running が出るまで繰り返す
  // Action は 1 tick に1つだけ tick() する。2つめは積むだけにして、次の tick に回す
  Status tick();

  void halt() { truncate(0); }

  bool is_running() const { return !path_.empty(); }
  const std::vector<uint32_t>& path() const { return path_; }

 private:
  void push(uint32_t index);
  void pop(Status status);

  // 位置 length より上を、先端から halt して外す
  void truncate(size_t length);

  Tree& tree_;
  uint32_t root_;
  std::vector<uint32_t> path_;

  // need_check なノード（Timeout・While）の path_ 内の位置
  std::vector<uint32_t> checkpoints_;
};

}  // namespace kodama
