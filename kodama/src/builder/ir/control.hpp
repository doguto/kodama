#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/multiple_children_node.hpp"

namespace kodama::builder::ir {

enum class ControlKind : uint8_t {
  Sequence,
  SequenceWithMemory,
  Fallback,

  // 最適化でまとめた、すぐ終わる子だけの Sequence・Fallback。子を strand に積まず、その場で順に tick する
  SyncSequence,
  SyncFallback,
};

const char* kind_name(ControlKind kind);

// 子を順に、止める結果が出るまで実行する組み込みの制御ノード
class Control final : public MultipleChildrenNode {
 public:
  Control(std::string name, const Location& location, ControlKind kind, std::vector<std::unique_ptr<Node>> children)
      : MultipleChildrenNode(std::move(name), location, std::move(children)), kind(kind) {}

  void accept(Visitor& visitor) const override;

  ControlKind kind;
};

}  // namespace kodama::builder::ir
