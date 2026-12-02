#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "kodama/node/binder.hpp"
#include "kodama/script/ast.hpp"
#include "kodama/tree/kind.hpp"

namespace kodama {

struct Node {
  Kind kind;
  uint32_t end;   // このサブツリーの最後のノードの次（前順）
  uint32_t leaf;  // TreeDefinition::leaves のインデックス (Kind::Leaf)
  int32_t parameter = 0;
  int32_t second_parameter = 0;
};

// リーフの生成情報: 登録済みの型名とポート属性。
// code があれば組み込みのスクリプトノード（Script / Condition / Precondition の条件）
struct LeafSpecification {
  std::string type;
  Attributes attributes;
  std::shared_ptr<const script::Code> code;
};

// ツリーの外（ROS のコールバックなど）から値が入る変数の宣言
struct VariableDeclaration {
  std::string name;
  script::Type type = script::Type::Unknown;
  std::string initial_value;  // 空なら初期値なし
  bool has_initial_value = false;
};

// 平坦化したツリーとビルド時の解析結果。不変なので、1つの TreeDefinition から
// 任意個の Tree インスタンスを作れる。
struct TreeDefinition {
  std::vector<Node> nodes;          // 前順
  std::vector<std::string> names;   // ノードごと。デバッグ・トレース用
  std::vector<LeafSpecification> leaves;
  std::vector<VariableDeclaration> variables;

  // --- analyze() が設定する
  uint32_t max_depth = 0;                  // 根からリーフまでの最長チェーン（strand の容量）
  std::vector<int32_t> parallel_success_threshold;         // ノードごと: Parallel の成功閾値
  std::vector<int32_t> parallel_failure_threshold;         // ノードごと: Parallel の失敗閾値
  std::vector<uint32_t> reactive_scratch;  // ノードごと: Reactive* の作業用 strand
  std::vector<uint32_t> parallel_strands;  // ノードごと: Parallel の最初の子の strand
  uint32_t strand_count = 0;               // [0] はメインの strand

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
