#include "engines/btcpp/tree.hpp"

#include <cstdint>
#include <string>

#include "common/tree_spec.hpp"
#include "engines/btcpp/nodes.hpp"

namespace btcpp_engine {
namespace {

const char* tag(Control control) {
  switch (control) {
    case Control::Sequence: return "Sequence";
    case Control::ReactiveSequence: return "ReactiveSequence";
    case Control::ReactiveFallback: return "ReactiveFallback";
    case Control::Timeout: return "Timeout";
  }
  return "";
}

}  // namespace

void Tree::begin(Control control, int32_t parameter) {
  open_.push_back(tag(control));
  xml_ += "<" + open_.back();
  if (control == Control::Timeout) xml_ += " msec=\"" + std::to_string(parameter) + "\"";
  xml_ += ">";
}

void Tree::end() {
  xml_ += "</" + open_.back() + ">";
  open_.pop_back();
}

void Tree::leaf(const std::string& type, const Attributes& attributes) {
  xml_ += "<" + type;
  for (const auto& [port_name, port_value] : attributes) xml_ += " " + port_name + "=\"" + port_value + "\"";
  xml_ += "/>";
}

void Tree::finalize() {
  tree_ = factory().createTreeFromText(
      "<root BTCPP_format=\"4\" main_tree_to_execute=\"M\"><BehaviorTree ID=\"M\">" + xml_ + "</BehaviorTree></root>",
      blackboard_);
}

}  // namespace btcpp_engine
