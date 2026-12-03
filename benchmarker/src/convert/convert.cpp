#include "convert/convert.hpp"

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include <kodama/core/status.hpp>
#include <kodama/xml/xml.hpp>

namespace kodama_bench {

using kodama::Error;
using kodama::xml::Element;

namespace {

std::string read(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw Error(path + ": cannot open");

  std::stringstream stream;
  stream << in.rdbuf();
  return stream.str();
}

std::string escape(const std::string& text) {
  std::string escaped;
  for (char character : text) {
    if (character == '&') escaped += "&amp;";
    else if (character == '<') escaped += "&lt;";
    else if (character == '>') escaped += "&gt;";
    else if (character == '"') escaped += "&quot;";
    else escaped += character;
  }
  return escaped;
}

// 葉1つだけを囲む Repeat num_cycles=-1
bool is_synchronous_infinite_repeat(const Element& element) {
  if (element.name != "Repeat" || element.children.size() != 1 || !element.children[0].children.empty()) return false;

  auto* count = element.attribute("num_cycles");
  return count && *count == "-1";
}

struct Converter {
  const Model& model;
  bool fix_repeat = false;
  std::set<std::string> notes;
  std::ostringstream out;

  void node(const Element& element, int depth) {
    std::string tag = element.name;
    std::vector<std::pair<std::string, std::string>> attributes = element.attributes;

    if (fix_repeat && is_synchronous_infinite_repeat(element)) {
      tag = "KeepRunningUntilFailure";
      attributes.clear();
      notes.insert("rewrite: Repeat -1 around a single leaf -> KeepRunningUntilFailure");
    }

    auto take = [&](const char* name) {
      for (size_t index = 0; index < attributes.size(); index++) {
        if (attributes[index].first == name) {
          std::string text = attributes[index].second;
          attributes.erase(attributes.begin() + (long)index);
          return text;
        }
      }
      return std::string();
    };

    // BT.CPP v3 形式
    if (tag == "Action" || tag == "Condition" || tag == "Decorator" || tag == "Control") {
      std::string id = take("ID");
      if (!id.empty()) tag = id;
    }

    if (tag == "ScriptCondition") {
      tag = "Condition";
      for (auto& entry : attributes)
        if (entry.first == "code") entry.first = "if";
    }

    if (tag == "SubTree" || tag == "SubTreePlus") {
      tag = "SubTree";
      for (auto& entry : attributes)
        if (entry.first == "ID") entry.first = "id";
    }

    if (const NodeModel* node_model = model.find(tag)) {
      std::vector<std::pair<std::string, std::string>> kept;

      for (auto& [attribute_name, attribute_value] : attributes) {
        const PortDefinition* port = nullptr;
        for (auto& port_definition : node_model->ports)
          if (port_definition.name == attribute_name) port = &port_definition;

        // BT.CPP では「つながっていない」
        if (port && port->output && !port->input && attribute_value.empty()) {
          notes.insert("dropped empty output ports (unconnected in BT.CPP)");
          continue;
        }

        std::string value = attribute_value;
        static const std::regex suffix(R"(-?[0-9.]+[uUfFlL])");
        if (port && port->type.value_type != ValueType::String && std::regex_match(value, suffix)) {
          notes.insert("stripped C++ literal suffixes like 0u (BT.CPP ignores them)");
          value.pop_back();
        }

        kept.emplace_back(attribute_name, value);
      }

      attributes = std::move(kept);
    }

    out << std::string(depth * 2, ' ') << '<' << tag;
    for (auto& [attribute_name, attribute_value] : attributes) {
      out << ' ' << attribute_name << "=\"" << escape(attribute_value) << '"';
    }

    if (element.children.empty()) {
      out << "/>\n";
      return;
    }

    out << ">\n";
    for (auto& child : element.children) node(child, depth + 1);
    out << std::string(depth * 2, ' ') << "</" << tag << ">\n";
  }
};

}  // namespace

Converted convert(const Scenario& scenario, const Model& model) {
  Converter converter{model, scenario.fix_synchronous_repeat, {}, {}};
  std::set<std::string> seen;
  std::vector<std::pair<std::string, Element>> trees;

  std::function<void(const std::string&)> load = [&](const std::string& raw_path) {
    std::string path = std::filesystem::weakly_canonical(raw_path).string();
    if (!seen.insert(path).second) return;

    Element root = kodama::xml::parse(read(path), path);
    for (auto& child : root.children) {
      if (child.name == "include") {
        auto* include_path = child.attribute("path");
        if (!include_path) throw Error(path + ":" + std::to_string(child.line) + ": <include> without path");

        load((std::filesystem::path(path).parent_path() / *include_path).string());
      } else if (child.name == "BehaviorTree") {
        auto* id = child.attribute("ID");
        if (!id) throw Error(path + ":" + std::to_string(child.line) + ": <BehaviorTree> without ID");

        trees.emplace_back(*id, child);
      }
    }
  };
  for (auto& file : scenario.files) load(file);

  converter.out << "<Kodama main=\"" << escape(scenario.main) << "\">\n";

  for (auto& [name, specification] : scenario.variables) {
    std::string type = specification, initial_value;
    auto equal_position = specification.find('=');
    if (equal_position != std::string::npos) {
      type = specification.substr(0, equal_position);
      initial_value = specification.substr(equal_position + 1);
      while (!initial_value.empty() && initial_value.front() == ' ') initial_value.erase(0, 1);
    }
    while (!type.empty() && type.back() == ' ') type.pop_back();

    converter.out << "  <Variable name=\"" << escape(name) << "\" type=\"" << escape(type) << '"';
    if (equal_position != std::string::npos) converter.out << " initial_value=\"" << escape(initial_value) << '"';
    converter.out << "/>\n";
  }

  // 同じ ID が複数ファイルにある場合は、BT.CPP と同じく後のものが勝つ
  std::vector<std::pair<std::string, const Element*>> unique_trees;
  for (auto& [id, element] : trees) {
    bool duplicated = false;
    for (auto& unique_entry : unique_trees) {
      if (unique_entry.first == id) {
        unique_entry.second = &element;
        duplicated = true;
      }
    }
    if (!duplicated) unique_trees.emplace_back(id, &element);
  }

  for (auto& [id, element] : unique_trees) {
    converter.out << "  <Tree id=\"" << escape(id) << "\">\n";
    for (auto& child : element->children) converter.node(child, 2);
    converter.out << "  </Tree>\n";
  }

  converter.out << "</Kodama>\n";

  Converted converted;
  converted.kodama_xml = converter.out.str();

  // BT.CPP 用: そのまま書き出す。仮想時計ではタイマースレッドを使う組み込みを差し替え版の名前にする
  std::ostringstream output;
  std::function<void(const Element&, int)> put = [&](const Element& element, int depth) {
    std::string tag = element.name;
    auto attributes = element.attributes;

    if (scenario.fix_synchronous_repeat && is_synchronous_infinite_repeat(element)) {
      tag = "KeepRunningUntilFailure";
      attributes.clear();
    }
    if (scenario.virtual_clock && (tag == "Delay" || tag == "Timeout" || tag == "Sleep")) tag = "KodamaBench" + tag;

    output << std::string(depth * 2, ' ') << '<' << tag;
    for (auto& [attribute_name, attribute_value] : attributes) {
      output << ' ' << attribute_name << "=\"" << escape(attribute_value) << '"';
    }

    if (element.children.empty()) {
      output << "/>\n";
      return;
    }

    output << ">\n";
    for (auto& child : element.children) put(child, depth + 1);
    output << std::string(depth * 2, ' ') << "</" << tag << ">\n";
  };

  output << "<root BTCPP_format=\"4\">\n";
  for (auto& [id, element] : unique_trees) put(*element, 1);
  output << "</root>\n";

  converted.btcpp_xml = output.str();
  converted.notes.assign(converter.notes.begin(), converter.notes.end());
  return converted;
}

}  // namespace kodama_bench
