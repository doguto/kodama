#include "engines/kodama/tree.hpp"

#include <kodama/tree.hpp>
#include <kodama/tree/kind.hpp>

#include <cstdint>
#include <memory>

#include "common/tree_spec.hpp"
#include "engines/kodama/nodes.hpp"

namespace kd {
namespace {

kodama::Kind kind(Control c) {
  switch (c) {
    case Control::Sequence: return kodama::Kind::Sequence;
    case Control::ReactiveSequence: return kodama::Kind::ReactiveSequence;
    case Control::ReactiveFallback: return kodama::Kind::ReactiveFallback;
    case Control::Timeout: return kodama::Kind::Timeout;
  }
  return kodama::Kind::Sequence;
}

}  // namespace

void Tree::begin(Control c, int32_t param) { builder_.begin(kind(c), param); }

void Tree::finalize() { tree_ = std::make_unique<kodama::Tree>(builder_.build(), registry(), bb_); }

}  // namespace kd
