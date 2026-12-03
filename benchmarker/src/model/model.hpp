// ノードの型情報（BT.CPP の <TreeNodesModel>）
#pragma once
#include <map>
#include <string>
#include <vector>

#include "model/types.hpp"

namespace kodama_bench {

struct PortDefinition {
  // InOut は両方として扱う
  bool output = false;
  bool input = true;

  std::string name;
  PortType type;
};

struct NodeModel {
  std::string id;
  // Action / Condition / Decorator / Control
  std::string category;
  std::vector<PortDefinition> ports;
};

class Model {
 public:
  void load(const std::string& path);

  const NodeModel* find(const std::string& id) const;
  const std::map<std::string, NodeModel>& nodes() const { return nodes_; }

  // 独自型には番号を振る
  PortType type_of(const std::string& type_name);

 private:
  std::map<std::string, NodeModel> nodes_;
  std::map<std::string, int> opaque_;
};

}  // namespace kodama_bench
