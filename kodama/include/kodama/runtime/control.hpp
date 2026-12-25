#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "kodama/runtime/node.hpp"

namespace kodama {

namespace builder {
class NodeGenerator;
}

// 子を1つ以上持つノード。TreeBuilder::register_node<T>("Name") で登録し、XML では子を1つ以上書く。
// 子は親と同じ strand に積まれるので、Control 自身は Action に数えない。
// tick() は入るときに呼ばれ、enter_child(position) で子に入るか、done() で終わる。子が終わると next() が呼ばれる
class Control : public Node {
 protected:
  Control() = default;
  explicit Control(const detail::UsesActionSlot slot) : Node(slot) {}

  size_t child_count() const { return children_.size(); }

  NodeResult enter_child(const size_t position) const { return running_child(children_[position]); }

  // 子ごとに strand を持つ Parallel が、子を start() するのに使う
  uint32_t child_index(const size_t position) const { return children_[position]; }

 private:
  friend class builder::NodeGenerator;

  std::vector<uint32_t> children_;
};

}  // namespace kodama
