#include "engines/kodama/tree.hpp"

#include <kodama/tree.hpp>
#include <kodama/tree/kind.hpp>

#include <cstdint>
#include <memory>

#include "common/tree_spec.hpp"
#include "engines/kodama/nodes.hpp"

namespace kodama_engine {
namespace {

kodama::Kind kind(Control control) {
  switch (control) {
    case Control::Sequence: return kodama::Kind::Sequence;
    case Control::ReactiveSequence: return kodama::Kind::ReactiveSequence;
    case Control::ReactiveFallback: return kodama::Kind::ReactiveFallback;
    case Control::Timeout: return kodama::Kind::Timeout;
  }
  return kodama::Kind::Sequence;
}

}  // namespace

void Tree::begin(Control control, int32_t parameter) { builder_.begin(kind(control), parameter); }

void Tree::finalize() { tree_ = std::make_unique<kodama::Tree>(builder_.build(), registry(), blackboard_); }

}  // namespace kodama_engine
