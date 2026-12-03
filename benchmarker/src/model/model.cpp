#include "model/model.hpp"

#include <fstream>
#include <sstream>

#include <kodama/core/status.hpp>
#include <kodama/xml/xml.hpp>

namespace kodama_bench {

PortType Model::type_of(const std::string& raw) {
  std::string text;
  for (char character : raw)
    if (character != ' ') text += character;

  PortType type;
  type.name = raw;

  const bool is_integer = text == "int" || text == "int32_t" || text == "long" || text == "int64_t" || text == "short";
  const bool is_unsigned_integer =
      text == "unsigned" || text == "unsignedint" || text == "uint32_t" || text == "unsignedlong" || text == "uint64_t";
  const bool is_string = text == "std::string" || text == "string" || text.rfind("std::__cxx11::basic_string", 0) == 0;

  if (text == "bool") type.value_type = ValueType::Boolean;
  else if (is_integer) type.value_type = ValueType::Integer;
  else if (is_unsigned_integer) type.value_type = ValueType::UnsignedInteger;
  else if (text == "double" || text == "float") type.value_type = ValueType::Double;
  else if (is_string) type.value_type = ValueType::String;
  else {
    type.value_type = ValueType::Opaque;

    auto found = opaque_.find(text);
    if (found == opaque_.end()) {
      if ((int)opaque_.size() >= kMaxOpaque) throw kodama::Error("too many distinct custom port types (max 32)");
      found = opaque_.emplace(text, (int)opaque_.size()).first;
    }
    type.opaque = found->second;
  }

  return type;
}

void Model::load(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw kodama::Error(path + ": cannot open");

  std::stringstream stream;
  stream << in.rdbuf();
  auto root = kodama::xml::parse(stream.str(), path, true);

  const kodama::xml::Element* tree_nodes_model = root.name == "TreeNodesModel" ? &root : nullptr;
  for (auto& child : root.children)
    if (child.name == "TreeNodesModel") tree_nodes_model = &child;
  if (!tree_nodes_model) throw kodama::Error(path + ": no <TreeNodesModel>");

  for (auto& node : tree_nodes_model->children) {
    NodeModel model;
    model.category = node.name;
    if (auto* id = node.attribute("ID")) model.id = *id;
    else throw kodama::Error(path + ":" + std::to_string(node.line) + ": node model without ID");

    for (auto& port : node.children) {
      PortDefinition definition;
      if (port.name == "input_port") definition.output = false;
      else if (port.name == "output_port") definition.output = true, definition.input = false;
      else if (port.name == "inout_port") definition.output = true;
      else continue;

      if (auto* given_name = port.attribute("name")) definition.name = *given_name;
      definition.type = type_of(port.attribute("type") ? *port.attribute("type") : "std::string");
      model.ports.push_back(std::move(definition));
    }

    nodes_[model.id] = std::move(model);
  }
}

const NodeModel* Model::find(const std::string& id) const {
  auto found = nodes_.find(id);
  return found == nodes_.end() ? nullptr : &found->second;
}

}  // namespace kodama_bench
