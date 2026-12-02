#include "model/model.hpp"

#include <fstream>
#include <sstream>

#include <kodama/core/status.hpp>
#include <kodama/xml/xml.hpp>

namespace kb {

PortType Model::type_of(const std::string& raw) {
  std::string t;
  for (char c : raw)
    if (c != ' ') t += c;
  PortType p;
  p.name = raw;
  if (t == "bool") p.vt = VT::Bool;
  else if (t == "int" || t == "int32_t" || t == "long" || t == "int64_t" || t == "short") p.vt = VT::Int;
  else if (t == "unsigned" || t == "unsignedint" || t == "uint32_t" || t == "unsignedlong" || t == "uint64_t") p.vt = VT::UInt;
  else if (t == "double" || t == "float") p.vt = VT::Double;
  else if (t == "std::string" || t == "string" || t.rfind("std::__cxx11::basic_string", 0) == 0) p.vt = VT::String;
  else {
    p.vt = VT::Opaque;
    auto it = opaque_.find(t);
    if (it == opaque_.end()) {
      if ((int)opaque_.size() >= kMaxOpaque) throw kodama::Error("too many distinct custom port types (max 32)");
      it = opaque_.emplace(t, (int)opaque_.size()).first;
    }
    p.opaque = it->second;
  }
  return p;
}

void Model::load(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw kodama::Error(path + ": cannot open");
  std::stringstream ss;
  ss << in.rdbuf();
  auto root = kodama::xml::parse(ss.str(), path, true);
  const kodama::xml::Element* tnm = root.name == "TreeNodesModel" ? &root : nullptr;
  for (auto& c : root.children)
    if (c.name == "TreeNodesModel") tnm = &c;
  if (!tnm) throw kodama::Error(path + ": no <TreeNodesModel>");
  for (auto& n : tnm->children) {
    NodeModel m;
    m.category = n.name;
    if (auto* id = n.attr("ID")) m.id = *id;
    else throw kodama::Error(path + ":" + std::to_string(n.line) + ": node model without ID");
    for (auto& p : n.children) {
      PortDef d;
      if (p.name == "input_port") d.output = false;
      else if (p.name == "output_port") d.output = true, d.input = false;
      else if (p.name == "inout_port") d.output = true;
      else continue;
      if (auto* nm = p.attr("name")) d.name = *nm;
      d.type = type_of(p.attr("type") ? *p.attr("type") : "std::string");
      m.ports.push_back(std::move(d));
    }
    nodes_[m.id] = std::move(m);
  }
}

const NodeModel* Model::find(const std::string& id) const {
  auto it = nodes_.find(id);
  return it == nodes_.end() ? nullptr : &it->second;
}

}  // namespace kb
