#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "kodama/detail/tree/kind.hpp"

namespace kodama {

struct Node {
  Kind kind;

  // このサブツリーの最後のノードの次（前順）
  uint32_t end;

  // Tree が持つ葉の配列のインデックス (Kind::Leaf など)
  uint32_t leaf;

  int32_t parameter = 0;
  int32_t second_parameter = 0;
};

// 実行用に平坦化したツリーと、構造の解析結果。Generator が作り、Tree が持つ
struct TreeDefinition {
  // 前順
  std::vector<Node> nodes;

  // ノードごと。デバッグ・トレース用
  std::vector<std::string> names;

  // 葉の数（Tree が持つ葉の配列の長さ）
  uint32_t leaf_count = 0;

  // --- compute_layout() が設定する

  // 根からリーフまでの最長チェーン（strand の容量）
  uint32_t max_depth = 0;

  // ノードごと: Parallel の成功・失敗の閾値
  std::vector<int32_t> parallel_success_threshold;
  std::vector<int32_t> parallel_failure_threshold;

  // ノードごと: Reactive* の作業用 strand
  std::vector<uint32_t> reactive_scratch;

  // ノードごと: Parallel の最初の子の strand
  std::vector<uint32_t> parallel_strands;

  // [0] はメインの strand
  uint32_t strand_count = 0;

  size_t size() const { return nodes.size(); }
  uint32_t first_child(uint32_t index) const { return index + 1; }
  uint32_t next_sibling(uint32_t child) const { return nodes[child].end; }

  uint32_t child_count(uint32_t index) const {
    uint32_t count = 0;
    for (uint32_t child = first_child(index); child < nodes[index].end; child = next_sibling(child)) count++;
    return count;
  }
};

}  // namespace kodama
