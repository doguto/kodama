#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "kodama/node/binder.hpp"
#include "kodama/tree/kind.hpp"

namespace kodama {

struct Node {
  Kind kind;
  uint32_t end;   // one past the last node of this subtree (pre-order)
  uint32_t leaf;  // index into TreeDef::leaves (Kind::Leaf)
  int32_t param = 0;
  int32_t param2 = 0;
};

// What to instantiate for a leaf: registered type name + port attributes.
struct LeafSpec {
  std::string type;
  Attrs attrs;
};

// Immutable tree definition: the flattened tree plus build-time analysis.
// One TreeDef can back any number of Tree instances.
struct TreeDef {
  std::vector<Node> nodes;          // pre-order
  std::vector<std::string> names;   // per node, for debugging / tracing
  std::vector<LeafSpec> leaves;

  // --- filled by analyze()
  uint32_t max_depth = 0;                  // longest root-to-leaf chain (strand capacity)
  std::vector<int32_t> par_need_s;         // per node: Parallel success threshold
  std::vector<int32_t> par_need_f;         // per node: Parallel failure threshold
  std::vector<uint32_t> reactive_scratch;  // per node: scratch strand of a Reactive*
  std::vector<uint32_t> parallel_strands;  // per node: first child strand of a Parallel
  uint32_t strand_count = 0;               // [0] is the main strand

  size_t size() const { return nodes.size(); }
  uint32_t first_child(uint32_t i) const { return i + 1; }
  uint32_t next_sibling(uint32_t c) const { return nodes[c].end; }
  uint32_t child_count(uint32_t i) const {
    uint32_t n = 0;
    for (uint32_t c = first_child(i); c < nodes[i].end; c = next_sibling(c)) n++;
    return n;
  }
};

}  // namespace kodama
