#include "kodama/tree.hpp"

#include <charconv>
#include <cstdlib>
#include <utility>

#include "kodama/node/builtin.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/script/program.hpp"

namespace kodama {

namespace {
// リーフのコンストラクタに渡す Binder は、リーフ本体が生成される前に
// 入力スロットと pure かどうかをここへ記録する。
struct Staging final : Leaf {
  Status tick(Ctx&) override { return Status::Failure; }
};

struct ScriptLeaf final : Leaf {
  script::Program p;
  explicit ScriptLeaf(script::Program prog) : p(std::move(prog)) {}
  Status tick(Ctx&) override {
    p.run();
    return Status::Success;
  }
};

struct ConditionLeaf final : Leaf {
  script::Program p;
  explicit ConditionLeaf(script::Program prog) : p(std::move(prog)) {
    pure = true;
    deps = p.reads();
  }
  Status tick(Ctx&) override { return p.test() ? Status::Success : Status::Failure; }
};

using script::Type;

SlotBase* make_slot(Blackboard& bb, const std::string& key, Type t) {
  switch (t) {
    case Type::Int: return bb.slot<int64_t>(key);
    case Type::Double: return bb.slot<double>(key);
    case Type::Bool: return bb.slot<bool>(key);
    case Type::String: return bb.slot<std::string>(key);
    case Type::Unknown: break;
  }
  return nullptr;
}

void set_init(SlotBase* s, const VarDecl& v) {
  const std::string& x = v.init;
  auto bad = [&] { throw Error("<Var " + v.name + ">: bad init value '" + x + "'"); };
  switch (script::slot_kind(*s)) {
    case script::SlotKind::Bool:
      if (x != "true" && x != "false") bad();
      static_cast<Slot<bool>*>(s)->value = x == "true";
      break;
    case script::SlotKind::I32: static_cast<Slot<int32_t>*>(s)->value = parse_value<int32_t>(x); break;
    case script::SlotKind::I64: static_cast<Slot<int64_t>*>(s)->value = parse_value<int64_t>(x); break;
    case script::SlotKind::U32: static_cast<Slot<uint32_t>*>(s)->value = parse_value<uint32_t>(x); break;
    case script::SlotKind::Double: static_cast<Slot<double>*>(s)->value = parse_value<double>(x); break;
    case script::SlotKind::Float: static_cast<Slot<float>*>(s)->value = parse_value<float>(x); break;
    case script::SlotKind::String: static_cast<Slot<std::string>*>(s)->value = x; break;
    case script::SlotKind::None: bad();
  }
}

// スクリプトの変数の型を決めてスロットを用意し、各スクリプトをコンパイルする
void bind_scripts(const TreeDef& def, Blackboard& bb, std::vector<std::unique_ptr<Leaf>>& leaves) {
  std::vector<const script::Code*> codes;
  for (auto& l : def.leaves)
    if (l.code) codes.push_back(l.code.get());
  if (codes.empty() && def.vars.empty()) return;

  // 既存スロット（葉のポート・事前の set）と <Var> 宣言を、型の決まった種にする
  script::Env env;
  auto seed = [&](const std::string& name) {
    if (env.count(name)) return;
    if (SlotBase* s = bb.find(name)) {
      Type t = script::type_of(script::slot_kind(*s));
      if (t == Type::Unknown) throw Error("blackboard key '" + name + "' has a type scripts cannot use");
      env[name] = {t, true};
    }
  };
  for (auto& v : def.vars) {
    seed(v.name);
    auto it = env.find(v.name);
    if (it != env.end() && it->second.type != v.type)
      throw Error("<Var " + v.name + "> is declared " + script::type_name(v.type) + " but the blackboard key is " +
                  script::type_name(it->second.type));
    env[v.name] = {v.type, true};
  }
  for (auto* c : codes) script::collect_vars(*c, seed);
  script::infer(codes, env, true);

  for (auto& [name, vi] : env)
    if (!bb.find(name)) make_slot(bb, name, vi.type);
  for (auto& v : def.vars) {
    SlotBase* s = bb.find(v.name);
    if (v.has_init && s->version == 0) set_init(s, v);
  }
  for (size_t i = 0; i < def.leaves.size(); i++) {
    const auto* c = def.leaves[i].code.get();
    if (!c) continue;
    auto prog = script::Program::compile(*c, env, bb);
    if (c->condition) leaves[i] = std::make_unique<ConditionLeaf>(std::move(prog));
    else leaves[i] = std::make_unique<ScriptLeaf>(std::move(prog));
  }
}
}  // namespace

Tree::Tree(std::shared_ptr<const TreeDef> def, const Registry& registry, std::shared_ptr<Blackboard> bb)
    : def_(std::move(def)), bb_(std::move(bb)) {
  if (!def_) throw Error("null tree definition");
  leaves_.resize(def_->leaves.size());
  // 葉を持つノード（Leaf・Precondition・Switch・Decorator）
  std::vector<uint32_t> owner(def_->leaves.size(), 0);
  for (uint32_t i = 0; i < def_->size(); i++) {
    const Node& n = def_->nodes[i];
    const uint32_t count = n.kind == Kind::Switch ? (uint32_t)n.param
                           : (n.kind == Kind::Leaf || n.kind == Kind::Precondition || n.kind == Kind::Decorator) ? 1 : 0;
    for (uint32_t k = 0; k < count; k++) owner[n.leaf + k] = i;
  }
  // 1. 登録された葉（ポートのスロットが作られる）
  for (uint32_t l = 0; l < def_->leaves.size(); l++) {
    const uint32_t i = owner[l];
    const Node& n = def_->nodes[i];
    const LeafSpec& spec = def_->leaves[l];
    if (spec.code) continue;
    const auto* make = registry.find(spec.type);
    if (!make) make = builtin_registry().find(spec.type);
    if (!make) throw Error(def_->names[i] + ": unknown node type '" + spec.type + "'");
    Staging staging;
    Binder b(*bb_, spec.attrs, &staging);
    std::unique_ptr<Leaf> leaf;
    try {
      leaf = (*make)(b);
    } catch (const Error& e) {
      throw Error(def_->names[i] + ": " + e.what());
    }
    const bool deco = dynamic_cast<Decorator*>(leaf.get()) != nullptr;
    if (n.kind == Kind::Decorator && !deco)
      throw Error(def_->names[i] + ": '" + spec.type + "' is a leaf and cannot have a child");
    if (n.kind != Kind::Decorator && deco)
      throw Error(def_->names[i] + ": '" + spec.type + "' is a decorator and needs exactly one child");
    leaf->deps = std::move(staging.deps);
    leaf->pure = !deco && (leaf->pure || staging.pure);
    leaves_[l] = std::move(leaf);
  }
  // 2. スクリプト（ポートの型も含めて型検査してからコンパイル）
  bind_scripts(*def_, *bb_, leaves_);
  inv_.init(*def_, leaves_);
  exec_ = std::make_unique<Executor>(*def_, leaves_, inv_, ctx_);
}

}  // namespace kodama
