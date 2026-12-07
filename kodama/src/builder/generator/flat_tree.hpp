#pragma once
#include <cstdint>
#include <vector>

#include "builder/ir.hpp"
#include "kodama/detail/tree/kind.hpp"

namespace kodama::builder {

struct FlatNode {
  Kind kind;

  // このサブツリーの最後のノードの次（前順）
  uint32_t end;

  // 元になった IR。パラメータ・条件・ポートはここから読む
  const ir::Node* source;
};

// 前順の配列にした木。Generator が実行時のノードを並べる順と、strand の容量を決める
struct FlatTree {
  std::vector<FlatNode> nodes;

  // 根から葉までの最長チェーン。どの strand の長さの上限にもなる
  uint32_t max_depth = 0;

  uint32_t first_child(uint32_t index) const;
  uint32_t next_sibling(uint32_t child) const { return nodes[child].end; }
  uint32_t child_count(uint32_t index) const;
};

// IR を前順の配列にする。IR は読むだけで書き換えない
FlatTree flatten(ir::Node& root);

}  // namespace kodama::builder
