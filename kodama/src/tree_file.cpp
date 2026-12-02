#include "kodama/tree/tree_file.hpp"

#include <charconv>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "kodama/core/status.hpp"
#include "kodama/script/check.hpp"
#include "kodama/script/parser.hpp"
#include "kodama/tree/builder.hpp"
#include "kodama/xml/xml.hpp"

namespace kodama {

namespace {

using xml::Element;

struct ControlSpec {
  Kind kind;
  const char* p1;  // 整数パラメータの属性名（無ければ nullptr）
  const char* p2;
  bool p1_required;
  int32_t p1_default, p2_default;
  const char* p1_alt = nullptr;  // BT.CPP での属性名
};

const ControlSpec* control(std::string_view tag) {
  static const std::pair<std::string_view, ControlSpec> table[] = {
      {"Sequence", {Kind::Sequence, nullptr, nullptr, false, 0, 0}},
      {"SequenceWithMemory", {Kind::SequenceWithMemory, nullptr, nullptr, false, 0, 0}},
      {"ReactiveSequence", {Kind::ReactiveSequence, nullptr, nullptr, false, 0, 0}},
      {"Fallback", {Kind::Fallback, nullptr, nullptr, false, 0, 0}},
      {"ReactiveFallback", {Kind::ReactiveFallback, nullptr, nullptr, false, 0, 0}},
      {"Parallel", {Kind::Parallel, "success_count", "failure_count", false, 0, 0}},
      {"ParallelAll", {Kind::ParallelAll, "max_failures", nullptr, false, 1, 0}},
      {"Inverter", {Kind::Inverter, nullptr, nullptr, false, 0, 0}},
      {"ForceSuccess", {Kind::ForceSuccess, nullptr, nullptr, false, 0, 0}},
      {"ForceFailure", {Kind::ForceFailure, nullptr, nullptr, false, 0, 0}},
      {"Repeat", {Kind::Repeat, "num_cycles", nullptr, true, 0, 0}},
      {"Retry", {Kind::Retry, "num_attempts", nullptr, true, 0, 0}},
      {"RetryUntilSuccessful", {Kind::Retry, "num_attempts", nullptr, true, 0, 0}},
      {"Timeout", {Kind::Timeout, "msec", nullptr, true, 0, 0}},
      {"Delay", {Kind::Delay, "msec", nullptr, true, 0, 0, "delay_msec"}},
      {"KeepRunningUntilFailure", {Kind::KeepRunningUntilFailure, nullptr, nullptr, false, 0, 0}},
  };
  for (auto& [n, s] : table)
    if (n == tag) return &s;
  return nullptr;
}

// SubTree の呼び出しごとのキー解決
struct Scope {
  const Scope* parent = nullptr;
  std::string prefix;                                         // 非公開キーの接頭辞（根は空）
  std::vector<std::pair<std::string, std::string>> args;      // 内側のキー -> 解決済みの値
  bool autoremap = false;

  std::string resolve(const std::string& key) const {
    if (!key.empty() && key[0] == '@') return "{" + key.substr(1) + "}";
    for (auto& [k, v] : args)
      if (k == key) return v;
    if (autoremap && parent) return parent->resolve(key);
    return "{" + prefix + key + "}";
  }
  // "{key}" ならキーを解決、それ以外はリテラルのまま
  std::string value(const std::string& v) const {
    if (v.size() >= 2 && v.front() == '{' && v.back() == '}') return resolve(v.substr(1, v.size() - 2));
    return v;
  }
};

class Loader {
 public:
  Loader(const Element& root, const std::string& file) : root_(root), file_(file) {}

  [[noreturn]] void fail(const Element& e, const std::string& msg) const {
    throw Error(file_ + ":" + std::to_string(e.line) + ":" + std::to_string(e.col) + ": " + msg);
  }

  const Element& tree(std::string_view id, const Element& at) const {
    for (auto& t : root_.children)
      if (t.name == "Tree" && *t.attr("id") == id) return t;
    fail(at, "unknown tree '" + std::string(id) + "'");
  }

  std::shared_ptr<const TreeDef> build(const Element& t) {
    TreeBuilder b;
    Scope root;
    stack_.clear();
    expand(b, t, root, "");
    for (auto& v : vars_) b.add_var(v);
    std::shared_ptr<const TreeDef> def;
    try {
      def = b.build();
    } catch (const Error& e) {
      fail(t, e.what());
    }
    // 読み込み時の意味解析。葉のポート由来の変数は型が未定のまま残し、Tree 生成時に確定させる
    script::Env env;
    for (auto& v : vars_) env[v.name] = {v.type, true};
    std::vector<const script::Code*> codes;
    for (auto& l : def->leaves)
      if (l.code) codes.push_back(l.code.get());
    script::infer(codes, env, false);
    return def;
  }

  void add_var(const Element& e) {
    VarDecl v;
    for (auto& [k, x] : e.attrs) {
      if (k == "name") v.name = x;
      else if (k == "type") {
        if (x == "int") v.type = script::Type::Int;
        else if (x == "double") v.type = script::Type::Double;
        else if (x == "bool") v.type = script::Type::Bool;
        else if (x == "string") v.type = script::Type::String;
        else fail(e, "<Var> type must be int, double, bool or string");
      } else if (k == "init") {
        v.init = x;
        v.has_init = true;
      } else {
        fail(e, "<Var> has no attribute '" + k + "'");
      }
    }
    if (v.name.empty()) fail(e, "<Var> requires 'name'");
    if (v.type == script::Type::Unknown) fail(e, "<Var> requires 'type'");
    if (!e.children.empty()) fail(e, "<Var> must not have children");
    for (auto& w : vars_)
      if (w.name == v.name) fail(e, "duplicate <Var " + v.name + ">");
    if (v.has_init) {
      bool ok = true;
      const std::string& x = v.init;
      if (v.type == script::Type::Int) {
        int64_t n;
        auto [q, ec] = std::from_chars(x.data(), x.data() + x.size(), n);
        ok = ec == std::errc() && q == x.data() + x.size();
      } else if (v.type == script::Type::Double) {
        char* end = nullptr;
        std::strtod(x.c_str(), &end);
        ok = !x.empty() && end == x.c_str() + x.size();
      } else if (v.type == script::Type::Bool) {
        ok = x == "true" || x == "false";
      }
      if (!ok) fail(e, "<Var " + v.name + "> init '" + x + "' is not a " + script::type_name(v.type));
    }
    vars_.push_back(std::move(v));
  }

 private:
  std::vector<script::Loc> locs(const Element& e, std::string_view key) const {
    std::vector<script::Loc> out;
    if (auto* p = e.pos_of(key))
      for (auto& x : *p) out.push_back({x.line, x.col});
    return out;
  }

  // SubTree の引数に合わせて変数名を付け替える。リテラルが渡された変数は定数になる
  void remap(script::Expr& x, const Scope& scope) const {
    for (auto& k : x.kids) remap(k, scope);
    if (x.op != script::Op::Var) return;
    std::string r = scope.value("{" + x.s + "}");
    if (r.size() >= 2 && r.front() == '{' && r.back() == '}') {
      x.s = r.substr(1, r.size() - 2);
      return;
    }
    x.op = script::Op::Lit;
    x.s.clear();
    int64_t n;
    auto [q, ec] = std::from_chars(r.data(), r.data() + r.size(), n);
    char* end = nullptr;
    double d = std::strtod(r.c_str(), &end);
    if (r == "true" || r == "false") {
      x.lit = script::Type::Bool;
      x.b = r == "true";
    } else if (!r.empty() && ec == std::errc() && q == r.data() + r.size()) {
      x.lit = script::Type::Int;
      x.i = n;
    } else if (!r.empty() && end == r.c_str() + r.size()) {
      x.lit = script::Type::Double;
      x.d = d;
    } else {
      x.lit = script::Type::String;
      x.s = r;
    }
  }

  std::shared_ptr<const script::Code> code(const Element& e, const char* key, bool condition, const Scope& scope) const {
    const std::string* src = e.attr(key);
    if (!src) fail(e, "<" + e.name + "> requires '" + key + "'");
    auto c = condition ? script::parse_condition(*src, file_, locs(e, key)) : script::parse_script(*src, file_, locs(e, key));
    if (condition) remap(c->cond, scope);
    for (auto& st : c->stmts) {
      remap(st.value, scope);
      std::string r = scope.value("{" + st.var + "}");
      if (r.size() < 2 || r.front() != '{' || r.back() != '}')
        throw Error(file_ + ":" + std::to_string(st.loc.line) + ":" + std::to_string(st.loc.col) + ": cannot assign to '" +
                    st.var + "': the SubTree argument is the literal '" + r + "'");
      st.var = r.substr(1, r.size() - 2);
    }
    return c;
  }

  // "{key}" なら変数、それ以外はリテラルの式（SubTree の付け替え込み）
  script::Expr operand(const std::string& raw, const Scope& scope, script::Loc loc) const {
    script::Expr x;
    x.loc = loc;
    if (raw.size() >= 2 && raw.front() == '{' && raw.back() == '}') {
      x.op = script::Op::Var;
      x.s = raw.substr(1, raw.size() - 2);
    } else {
      x.op = script::Op::Var;
      x.s = "\x01";  // remap でリテラルにする
    }
    Scope lit;
    if (x.s == "\x01") {
      lit.args.emplace_back(x.s, raw);
      remap(x, lit);
    } else {
      remap(x, scope);
    }
    return x;
  }

  // <Switch variable="{x}" case_1="a" case_2="b"> 子は case の数 + default。SwitchN も受け付ける
  void switch_node(TreeBuilder& b, const Element& e, const Scope& scope, const std::string& path, const std::string& name) {
    int expect = -1;
    if (e.name != "Switch") {
      std::string n = e.name.substr(6);
      auto [q, ec] = std::from_chars(n.data(), n.data() + n.size(), expect);
      if (ec != std::errc() || q != n.data() + n.size() || expect < 1) fail(e, "unknown element <" + e.name + ">");
    }
    const std::string* var = e.attr("variable");
    if (!var) fail(e, "<" + e.name + "> requires 'variable'");
    std::vector<const std::string*> cases;
    for (int k = 1;; k++) {
      const std::string* c = e.attr("case_" + std::to_string(k));
      if (!c) break;
      cases.push_back(c);
    }
    for (auto& [k, v] : e.attrs) {
      bool ok = k == "name" || k == "variable";
      for (size_t j = 0; j < cases.size(); j++) ok |= k == "case_" + std::to_string(j + 1);
      if (!ok) fail(e, "<" + e.name + "> has no attribute '" + k + "'");
    }
    if (cases.empty()) fail(e, "<" + e.name + "> requires case_1");
    if (expect > 0 && (int)cases.size() != expect)
      fail(e, "<" + e.name + "> requires case_1 .. case_" + std::to_string(expect));
    if (e.children.size() != cases.size() + 1)
      fail(e, "<" + e.name + "> needs " + std::to_string(cases.size() + 1) + " children (one per case and a default)");
    std::vector<LeafSpec> conds;
    script::Loc loc{e.line, e.col};
    for (auto* c : cases) {
      auto code = std::make_shared<script::Code>();
      code->file = file_;
      code->condition = true;
      code->cond.op = script::Op::Eq;
      code->cond.loc = loc;
      code->cond.kids.push_back(operand(*var, scope, loc));
      script::Expr cv = operand(*c, scope, loc);
      if (cv.op == script::Op::Lit) {  // 変数の型に合わせて読む（BT.CPP と同じく "1" は string とも int とも比べられる）
        cv.flex = true;
        cv.lit = script::Type::String;
        cv.s = *c;
      }
      code->cond.kids.push_back(std::move(cv));
      conds.push_back(LeafSpec{"Condition", {}, std::move(code)});
    }
    b.begin_with_leaves(Kind::Switch, std::move(conds), (int32_t)cases.size(), 0, name);
    for (auto& ch : e.children) node(b, ch, scope, path);
    b.end();
  }

  void only(const Element& e, std::initializer_list<std::string_view> keys) const {
    for (auto& [k, v] : e.attrs) {
      bool ok = k == "name";
      for (auto x : keys) ok |= k == x;
      if (!ok) fail(e, "<" + e.name + "> has no attribute '" + k + "'");
    }
  }

  int32_t integer(const Element& e, const std::string& key, const std::string& v) const {
    int32_t out = 0;
    auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), out);
    if (ec != std::errc() || p != v.data() + v.size())
      fail(e, "<" + e.name + "> " + key + "=\"" + v + "\" is not an integer");
    return out;
  }

  // Tree 要素の中身（ちょうど1つの子）を展開する
  void expand(TreeBuilder& b, const Element& t, const Scope& scope, const std::string& path) {
    const std::string& id = *t.attr("id");
    for (auto& s : stack_)
      if (s == id) fail(t, "recursive SubTree '" + id + "'");
    if (t.children.size() != 1) fail(t, "<Tree id=\"" + id + "\"> must have exactly one child");
    stack_.push_back(id);
    node(b, t.children[0], scope, path);
    stack_.pop_back();
  }

  void node(TreeBuilder& b, const Element& e, const Scope& scope, const std::string& path) {
    const std::string* nm = e.attr("name");
    std::string name = path + (nm ? *nm : e.name);

    if (e.name == "SubTree") {
      const std::string* id = e.attr("id");
      if (!id) fail(e, "<SubTree> requires 'id'");
      if (!e.children.empty()) fail(e, "<SubTree> must not have children");
      Scope inner;
      inner.parent = &scope;
      inner.prefix = scope.prefix + (nm ? *nm : *id) + "#" + std::to_string(++calls_[*id]) + "/";
      for (auto& [k, v] : e.attrs) {
        if (k == "id" || k == "name") continue;
        if (k == "_autoremap") {
          if (v != "true" && v != "false") fail(e, "_autoremap must be true or false");
          inner.autoremap = v == "true";
          continue;
        }
        inner.args.emplace_back(k, scope.value(v));
      }
      expand(b, tree(*id, e), inner, path + (nm ? *nm : *id) + "/");
      return;
    }

    if (const ControlSpec* c = control(e.name)) {
      int32_t p1 = c->p1_default, p2 = c->p2_default;
      bool has_p1 = false;
      for (auto& [k, v] : e.attrs) {
        if (k == "name") continue;
        if (c->p1 && (k == c->p1 || (c->p1_alt && k == c->p1_alt))) {
          p1 = integer(e, k, v);
          has_p1 = true;
        } else if (c->p2 && k == c->p2) {
          p2 = integer(e, k, v);
        } else {
          fail(e, "<" + e.name + "> has no attribute '" + k + "'");
        }
      }
      if (c->p1_required && !has_p1) fail(e, "<" + e.name + "> requires '" + c->p1 + "'");
      size_t n = e.children.size();
      if (is_decorator(c->kind) && n != 1) fail(e, "<" + e.name + "> must have exactly one child");
      if (!is_decorator(c->kind) && n == 0) fail(e, "<" + e.name + "> must have at least one child");
      b.begin(c->kind, p1, p2, name);
      for (auto& ch : e.children) node(b, ch, scope, path);
      b.end();
      return;
    }

    if (e.name.rfind("Switch", 0) == 0) {
      switch_node(b, e, scope, path, name);
      return;
    }

    if (e.name == "Script" || e.name == "Condition") {
      const bool cond = e.name == "Condition";
      only(e, {cond ? "if" : "code"});
      if (!e.children.empty()) fail(e, "<" + e.name + "> must not have children");
      b.leaf(LeafSpec{e.name, {}, code(e, cond ? "if" : "code", cond, scope)}, name);
      return;
    }
    if (e.name == "Precondition") {
      only(e, {"if", "else"});
      if (e.children.size() != 1) fail(e, "<Precondition> must have exactly one child");
      Status otherwise = Status::Failure;
      if (const std::string* x = e.attr("else")) {
        if (*x == "Failure" || *x == "FAILURE") otherwise = Status::Failure;
        else if (*x == "Success" || *x == "SUCCESS") otherwise = Status::Success;
        else fail(e, "<Precondition> else must be Success or Failure");
      }
      b.begin_precondition(LeafSpec{"Condition", {}, code(e, "if", true, scope)}, otherwise, name);
      node(b, e.children[0], scope, path);
      b.end();
      return;
    }

    if (e.name == "Tree" || e.name == "kodama" || e.name == "Var") fail(e, "<" + e.name + "> is not allowed here");
    Attrs attrs;
    for (auto& [k, v] : e.attrs)
      if (k != "name") attrs.emplace_back(k, scope.value(v));
    if (!e.children.empty()) {  // 子を持つ未知の要素は、登録された独自デコレータ
      if (e.children.size() != 1) fail(e, "<" + e.name + "> (a custom decorator) must have exactly one child");
      b.begin_with_leaves(Kind::Decorator, {LeafSpec{e.name, std::move(attrs), nullptr}}, 0, 0, name);
      node(b, e.children[0], scope, path);
      b.end();
      return;
    }
    b.leaf(e.name, std::move(attrs), name);
  }

  const Element& root_;
  const std::string& file_;
  std::vector<std::string> stack_;
  std::map<std::string, int> calls_;
  std::vector<VarDecl> vars_;
 public:
  size_t tree_count() const {
    size_t n = 0;
    for (auto& t : root_.children) n += t.name == "Tree";
    return n;
  }
};

}  // namespace

TreeFile TreeFile::parse(std::string_view text, const std::string& filename) {
  Element root = xml::parse(text, filename);
  Loader ld(root, filename);
  if (root.name != "kodama") ld.fail(root, "root element must be <kodama>");
  for (auto& t : root.children) {
    if (t.name == "Var") {
      ld.add_var(t);
      continue;
    }
    if (t.name != "Tree") ld.fail(t, "expected <Tree> or <Var>, got <" + t.name + ">");
    const std::string* id = t.attr("id");
    if (!id || id->empty()) ld.fail(t, "<Tree> requires 'id'");
    for (auto& [k, v] : t.attrs)
      if (k != "id") ld.fail(t, "<Tree> has no attribute '" + k + "'");
    for (auto& u : root.children)
      if (&u != &t && u.name == "Tree" && u.attr("id") && *u.attr("id") == *id && &u < &t) ld.fail(t, "duplicate tree '" + *id + "'");
  }
  if (ld.tree_count() == 0) ld.fail(root, "no <Tree> defined");

  TreeFile f;
  for (auto& [k, v] : root.attrs) {
    if (k == "main") f.main_ = v;
    else ld.fail(root, "<kodama> has no attribute '" + k + "'");
  }
  if (f.main_.empty()) {
    if (ld.tree_count() > 1) ld.fail(root, "<kodama> requires 'main' when it has several trees");
    for (auto& t : root.children)
      if (t.name == "Tree") f.main_ = *t.attr("id");
  }
  ld.tree(f.main_, root);
  for (auto& t : root.children)
    if (t.name == "Tree") f.trees_.emplace(*t.attr("id"), ld.build(t));
  return f;
}

TreeFile TreeFile::load(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw Error(path + ": cannot open");
  std::stringstream ss;
  ss << in.rdbuf();
  return parse(ss.str(), path);
}

std::shared_ptr<const TreeDef> TreeFile::get(std::string_view id) const {
  auto it = trees_.find(id);
  if (it == trees_.end()) throw Error("unknown tree '" + std::string(id) + "'");
  return it->second;
}

std::vector<std::string> TreeFile::ids() const {
  std::vector<std::string> out;
  for (auto& [k, v] : trees_) out.push_back(k);
  return out;
}

}  // namespace kodama
