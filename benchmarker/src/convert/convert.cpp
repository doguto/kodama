#include "convert/convert.hpp"

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include <kodama/core/status.hpp>
#include <kodama/xml/xml.hpp>

namespace kb {

using kodama::Error;
using kodama::xml::Element;

namespace {

std::string read(const std::string& p) {
  std::ifstream in(p);
  if (!in) throw Error(p + ": cannot open");
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::string esc(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

// 葉1つだけを囲む Repeat num_cycles=-1
bool sync_infinite_repeat(const Element& e) {
  if (e.name != "Repeat" || e.children.size() != 1 || !e.children[0].children.empty()) return false;
  auto* n = e.attr("num_cycles");
  return n && *n == "-1";
}

struct Conv {
  const Model& model;
  bool fix_repeat = false;
  std::set<std::string> notes;
  std::ostringstream out;

  void node(const Element& e, int depth) {
    std::string tag = e.name;
    std::vector<std::pair<std::string, std::string>> attrs = e.attrs;
    if (fix_repeat && sync_infinite_repeat(e)) {
      tag = "KeepRunningUntilFailure";
      attrs.clear();
      notes.insert("rewrite: Repeat -1 around a single leaf -> KeepRunningUntilFailure");
    }
    auto take = [&](const char* k) {
      for (size_t i = 0; i < attrs.size(); i++)
        if (attrs[i].first == k) {
          std::string v = attrs[i].second;
          attrs.erase(attrs.begin() + (long)i);
          return v;
        }
      return std::string();
    };
    if (tag == "Action" || tag == "Condition" || tag == "Decorator" || tag == "Control") {  // BT.CPP v3 形式
      std::string id = take("ID");
      if (!id.empty()) tag = id;
    }
    if (tag == "ScriptCondition") {
      tag = "Condition";
      for (auto& a : attrs)
        if (a.first == "code") a.first = "if";
    }
    if (tag == "SubTree" || tag == "SubTreePlus") {
      tag = "SubTree";
      for (auto& a : attrs)
        if (a.first == "ID") a.first = "id";
    }
    if (const NodeModel* m = model.find(tag)) {
      std::vector<std::pair<std::string, std::string>> kept;
      for (auto& [k, v] : attrs) {
        const PortDef* p = nullptr;
        for (auto& d : m->ports)
          if (d.name == k) p = &d;
        if (p && p->output && !p->input && v.empty()) {  // BT.CPP では「つながっていない」
          notes.insert("dropped empty output ports (unconnected in BT.CPP)");
          continue;
        }
        std::string val = v;
        static const std::regex suffix(R"(-?[0-9.]+[uUfFlL])");
        if (p && p->type.vt != VT::String && std::regex_match(val, suffix)) {
          notes.insert("stripped C++ literal suffixes like 0u (BT.CPP ignores them)");
          val.pop_back();
        }
        kept.emplace_back(k, val);
      }
      attrs = std::move(kept);
    }
    out << std::string(depth * 2, ' ') << '<' << tag;
    for (auto& [k, v] : attrs) out << ' ' << k << "=\"" << esc(v) << '"';
    if (e.children.empty()) {
      out << "/>\n";
      return;
    }
    out << ">\n";
    for (auto& c : e.children) node(c, depth + 1);
    out << std::string(depth * 2, ' ') << "</" << tag << ">\n";
  }
};

}  // namespace

Converted convert(const Scenario& sc, const Model& model) {
  Conv cv{model, sc.fix_sync_repeat, {}, {}};
  std::set<std::string> seen;
  std::vector<std::pair<std::string, Element>> trees;
  std::function<void(const std::string&)> load = [&](const std::string& p0) {
    std::string p = std::filesystem::weakly_canonical(p0).string();
    if (!seen.insert(p).second) return;
    Element root = kodama::xml::parse(read(p), p);
    for (auto& c : root.children) {
      if (c.name == "include") {
        auto* ip = c.attr("path");
        if (!ip) throw Error(p + ":" + std::to_string(c.line) + ": <include> without path");
        load((std::filesystem::path(p).parent_path() / *ip).string());
      } else if (c.name == "BehaviorTree") {
        auto* id = c.attr("ID");
        if (!id) throw Error(p + ":" + std::to_string(c.line) + ": <BehaviorTree> without ID");
        trees.emplace_back(*id, c);
      }
    }
  };
  for (auto& f : sc.files) load(f);

  cv.out << "<kodama main=\"" << esc(sc.main) << "\">\n";
  for (auto& [name, spec] : sc.vars) {
    std::string type = spec, init;
    auto eq = spec.find('=');
    if (eq != std::string::npos) {
      type = spec.substr(0, eq);
      init = spec.substr(eq + 1);
      while (!init.empty() && init.front() == ' ') init.erase(0, 1);
    }
    while (!type.empty() && type.back() == ' ') type.pop_back();
    cv.out << "  <Var name=\"" << esc(name) << "\" type=\"" << esc(type) << '"';
    if (eq != std::string::npos) cv.out << " init=\"" << esc(init) << '"';
    cv.out << "/>\n";
  }
  // 同じ ID が複数ファイルにある場合は、BT.CPP と同じく後のものが勝つ
  std::vector<std::pair<std::string, const Element*>> uniq;
  for (auto& [id, e] : trees) {
    bool dup = false;
    for (auto& u : uniq)
      if (u.first == id) u.second = &e, dup = true;
    if (!dup) uniq.emplace_back(id, &e);
  }
  for (auto& [id, e] : uniq) {
    cv.out << "  <Tree id=\"" << esc(id) << "\">\n";
    for (auto& c : e->children) cv.node(c, 2);
    cv.out << "  </Tree>\n";
  }
  cv.out << "</kodama>\n";
  Converted r;
  r.kodama_xml = cv.out.str();

  // BT.CPP 用: そのまま書き出す。仮想時計ではタイマースレッドを使う組み込みを差し替え版の名前にする
  std::ostringstream bt;
  std::function<void(const Element&, int)> put = [&](const Element& e, int d) {
    std::string tag = e.name;
    auto attrs = e.attrs;
    if (sc.fix_sync_repeat && sync_infinite_repeat(e)) tag = "KeepRunningUntilFailure", attrs.clear();
    if (sc.virtual_clock && (tag == "Delay" || tag == "Timeout" || tag == "Sleep")) tag = "Kb" + tag;
    bt << std::string(d * 2, ' ') << '<' << tag;
    for (auto& [k, v] : attrs) bt << ' ' << k << "=\"" << esc(v) << '"';
    if (e.children.empty()) {
      bt << "/>\n";
      return;
    }
    bt << ">\n";
    for (auto& c : e.children) put(c, d + 1);
    bt << std::string(d * 2, ' ') << "</" << tag << ">\n";
  };
  bt << "<root BTCPP_format=\"4\">\n";
  for (auto& [id, e] : uniq) put(*e, 1);
  bt << "</root>\n";
  r.btcpp_xml = bt.str();
  r.notes.assign(cv.notes.begin(), cv.notes.end());
  return r;
}

}  // namespace kb
