#include <kodama/kodama.hpp>
#include <kodama/script/check.hpp>
#include <kodama/script/parser.hpp>
#include <kodama/script/program.hpp>

#include <set>

#include "engines/engine.hpp"
#include "model/values.hpp"

namespace kodama {
template <int N>
struct Parse<kb::Opaque<N>> {
  static kb::Opaque<N> from(std::string_view) { return {}; }
};
}  // namespace kodama

namespace kb {

namespace {

using namespace kodama;

// 文字列をスロットの型で書き込む
void set_text(SlotBase* s, const std::string& v) {
  using script::SlotKind;
  switch (script::slot_kind(*s)) {
    case SlotKind::Bool: static_cast<Slot<bool>*>(s)->value = from_text<bool>(v); break;
    case SlotKind::I32: static_cast<Slot<int32_t>*>(s)->value = from_text<int32_t>(v); break;
    case SlotKind::I64: static_cast<Slot<int64_t>*>(s)->value = from_text<int64_t>(v); break;
    case SlotKind::U32: static_cast<Slot<uint32_t>*>(s)->value = from_text<uint32_t>(v); break;
    case SlotKind::Double: static_cast<Slot<double>*>(s)->value = from_text<double>(v); break;
    case SlotKind::Float: static_cast<Slot<float>*>(s)->value = from_text<float>(v); break;
    case SlotKind::String: static_cast<Slot<std::string>*>(s)->value = v; break;
    case SlotKind::None: throw Error("cannot set a value of this type from a scenario");
  }
  s->bump();
}

class KMock final : public Leaf {
 public:
  KMock(Binder& b, const MockSpec& spec, SimClock& clock, std::vector<const char*>* trace)
      : trace_(trace) {
    core_.spec = &spec;
    core_.clock = &clock;
    for (auto& p : spec.model->ports) {
      if (!b.has(p.name)) continue;
      const std::string raw = *b.attr(p.name);
      if (p.input && !p.output) {
        with_type(p.type, [&]<class T>() { ins_.push_back({&b.in<T>(p.name).get(), &p.type}); });
        attrs_.emplace_back(p.name, raw);
        types_.push_back(&p.type);
      } else {
        const bool keyed = raw.size() >= 2 && raw.front() == '{';
        if (!keyed) continue;
        std::vector<std::string> given;
        for (auto& [k, v] : spec.b.outputs)
          if (k == p.name) given = v;
        with_type(p.type, [&]<class T>() {
          auto out = b.out<T>(p.name);
          std::vector<T> vs;
          for (auto& g : given) vs.push_back(from_text<T>(g));
          if (vs.empty()) vs.push_back(T{});
          outs_.push_back([out, vs](size_t k) mutable { out.set(vs[std::min(k, vs.size() - 1)]); });
        });
      }
    }
  }

  // Tree の生成後（全スロットがそろってから）until をコンパイルする
  void init(Blackboard& bb, const std::string& file) {
    const auto& b = core_.spec->b;
    if (b.wait != Behavior::Wait::Until) return;
    auto code = script::parse_condition(b.until, file + " (" + core_.spec->type + ".until)");
    std::function<void(script::Expr&)> remap = [&](script::Expr& e) {
      for (auto& k : e.kids) remap(k);
      if (e.op != script::Op::Var) return;
      for (size_t i = 0; i < attrs_.size(); i++) {
        if (attrs_[i].first != e.s) continue;
        const std::string& raw = attrs_[i].second;
        if (raw.size() >= 2 && raw.front() == '{' && raw.back() == '}') {
          e.s = raw.substr(1, raw.size() - 2);
        } else {  // リテラルのポートは定数
          e.op = script::Op::Lit;
          switch (types_[i]->vt) {
            case VT::Bool: e.lit = script::Type::Bool, e.b = from_text<bool>(raw); break;
            case VT::Int: case VT::UInt: e.lit = script::Type::Int, e.i = from_text<int64_t>(raw); break;
            case VT::Double: e.lit = script::Type::Double, e.d = from_text<double>(raw); break;
            default: e.lit = script::Type::String, e.s = raw; break;
          }
        }
        return;
      }
    };
    remap(code->cond);
    script::Env env;
    script::collect_vars(*code, [&](const std::string& n) {
      SlotBase* s = bb.find(n);
      if (!s) throw Error(core_.spec->type + ".until: '" + n + "' is neither an input port nor a declared var");
      env[n] = {script::type_of(script::slot_kind(*s)), true};
    });
    script::infer({code.get()}, env, true);
    prog_ = std::make_unique<script::Program>(script::Program::compile(*code, env, bb));
  }

  Status tick(Ctx&) override {
    count_leaf_tick(core_.spec->model->id);
    if (trace_) trace_->push_back(core_.spec->model->id.c_str());
    for (auto& in : ins_) with_type(*in.t, [&]<class T>() { consume(*static_cast<const T*>(in.p)); });
    Status s;
    if (!core_.step(s, [&] { return prog_->test(); })) return Status::Running;
    if (g_log_leaves) {
      auto t = std::chrono::duration<double>(core_.clock->now().time_since_epoch()).count() - 3600.0;
      std::printf("  %9.3fs  %-8s %s\n", t, s == Status::Success ? "Success" : "Failure", core_.spec->model->id.c_str());
    }
    for (auto& o : outs_) o(done_);
    done_++;
    return s;
  }
  void halt() override { core_.halt(); }

 private:
  struct In {
    const void* p;
    const PortType* t;
  };
  MockCore core_;
  std::vector<In> ins_;
  std::vector<std::function<void(size_t)>> outs_;
  size_t done_ = 0;
  std::vector<std::pair<std::string, std::string>> attrs_;
  std::vector<const PortType*> types_;
  std::unique_ptr<script::Program> prog_;
  std::vector<const char*>* trace_;
};

struct Cover final : Tracer {
  std::vector<uint8_t> hit;
  void on_status(uint32_t n, Status, Status, const Ctx&) override { hit[n] = 1; }
};

class KodamaEngine final : public Engine {
 public:
  KodamaEngine(const Scenario& sc, Model& model, const std::string& xml, SimClock& clock, RunResult& r) : clock_(clock) {
    auto t0 = std::chrono::steady_clock::now();
    auto file = TreeFile::parse(xml, sc.main + " (converted)");
    for (auto& [id, m] : model.nodes()) {
      if (m.category != "Action" && m.category != "Condition") continue;
      const NodeModel* mp = &m;
      reg_.add(id, [this, mp, &sc, &r](Binder& b) -> std::unique_ptr<Leaf> {
        auto b2 = sc.behavior_of(mp->id, [&](const std::string& k) { return b.attr(k); });
        MockSpec* sp = specs_.emplace_back(std::make_unique<MockSpec>(MockSpec{mp->id, mp, std::move(b2)})).get();
        auto p = std::make_unique<KMock>(b, *sp, clock_, &r.trace);
        mocks_.push_back(p.get());
        return p;
      });
    }
    tree_ = std::make_unique<Tree>(file.get(sc.main), reg_);
    for (auto* m : mocks_) m->init(tree_->blackboard(), sc.path);
    if (clock.virt) tree_->set_clock([](void* c) { return static_cast<SimClock*>(c)->vt; }, &clock_);
    cover_.hit.assign(tree_->size(), 0);
    tree_->set_tracer(&cover_);
    r.build_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }

  void apply(const std::string& key, const std::string& value) override {
    SlotBase* s = tree_->blackboard().find(key);
    if (!s) throw Error("input '" + key + "' is not a key of the tree (declare it in vars)");
    set_text(s, value);
  }
  Status tick() override { return tree_->tick(); }

  void after_tick(double t, RunResult& r) override {
    // 実行中の葉がどの SubTree の中にいるか
    const auto& path = tree_->running_path();
    std::string where;
    if (!path.empty()) {
      const std::string& n = tree_->names()[path.back()];
      auto slash = n.rfind('/');
      where = slash == std::string::npos ? "(top)" : n.substr(0, slash);
    }
    if (r.timeline.empty() || r.timeline.back().second != where) r.timeline.emplace_back(t, where);
  }

  void finish(RunResult& r) override {
    r.nodes = tree_->size();
    std::set<std::string> names, unreached;
    for (uint32_t i = 0; i < tree_->size(); i++) {
      const std::string& n = tree_->names()[i];
      if (cover_.hit[i]) {
        r.reached_nodes++;
        names.insert(n);
        for (size_t p = n.find('/'); p != std::string::npos; p = n.find('/', p + 1)) names.insert(n.substr(0, p));
        auto slash = n.rfind('/');
        names.insert(slash == std::string::npos ? n : n.substr(slash + 1));
      } else if (tree_->definition().nodes[i].kind == Kind::Leaf) {
        unreached.insert(n);
      }
    }
    r.reached_names.assign(names.begin(), names.end());
    r.unreached.assign(unreached.begin(), unreached.end());
  }

 private:
  SimClock& clock_;
  Registry reg_;
  std::vector<std::unique_ptr<MockSpec>> specs_;
  std::vector<KMock*> mocks_;
  std::unique_ptr<Tree> tree_;
  Cover cover_;
};

}  // namespace

std::unique_ptr<Engine> make_kodama(const Scenario& sc, Model& model, const std::string& kodama_xml, SimClock& clock,
                                    RunResult& r) {
  return std::make_unique<KodamaEngine>(sc, model, kodama_xml, clock, r);
}

}  // namespace kb
