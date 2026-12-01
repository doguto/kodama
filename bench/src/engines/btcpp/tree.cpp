#include "engines/btcpp/tree.hpp"

#include <cstdint>
#include <string>

#include "common/tree_spec.hpp"
#include "engines/btcpp/nodes.hpp"

namespace bt {
namespace {

const char* tag(Control c) {
  switch (c) {
    case Control::Sequence: return "Sequence";
    case Control::ReactiveSequence: return "ReactiveSequence";
    case Control::ReactiveFallback: return "ReactiveFallback";
    case Control::Timeout: return "Timeout";
  }
  return "";
}

}  // namespace

void Tree::begin(Control c, int32_t param) {
  open_.push_back(tag(c));
  xml_ += "<" + open_.back();
  if (c == Control::Timeout) xml_ += " msec=\"" + std::to_string(param) + "\"";
  xml_ += ">";
}

void Tree::end() {
  xml_ += "</" + open_.back() + ">";
  open_.pop_back();
}

void Tree::leaf(const std::string& type, const Attrs& attrs) {
  xml_ += "<" + type;
  for (const auto& [k, v] : attrs) xml_ += " " + k + "=\"" + v + "\"";
  xml_ += "/>";
}

void Tree::finalize() {
  tree_ = factory().createTreeFromText(
      "<root BTCPP_format=\"4\" main_tree_to_execute=\"M\"><BehaviorTree ID=\"M\">" + xml_ + "</BehaviorTree></root>",
      bb_);
}

}  // namespace bt
