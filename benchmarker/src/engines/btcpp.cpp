#include <behaviortree_cpp/bt_factory.h>
#include <behaviortree_cpp/loggers/abstract_logger.h>
#include <kodama/kodama.hpp>
#include <kodama/script/check.hpp>
#include <kodama/script/parser.hpp>
#include <kodama/script/program.hpp>

#include <filesystem>
#include <set>

#include "engines/engine.hpp"
#include "model/values.hpp"

// 独自型はリテラルから作れない（既定値）
#define KB_OPAQUE(N) \
  template <>        \
  inline kb::Opaque<N> BT::convertFromString<kb::Opaque<N>>(BT::StringView) { return {}; }
KB_OPAQUE(0) KB_OPAQUE(1) KB_OPAQUE(2) KB_OPAQUE(3) KB_OPAQUE(4) KB_OPAQUE(5) KB_OPAQUE(6) KB_OPAQUE(7)
KB_OPAQUE(8) KB_OPAQUE(9) KB_OPAQUE(10) KB_OPAQUE(11) KB_OPAQUE(12) KB_OPAQUE(13) KB_OPAQUE(14) KB_OPAQUE(15)
KB_OPAQUE(16) KB_OPAQUE(17) KB_OPAQUE(18) KB_OPAQUE(19) KB_OPAQUE(20) KB_OPAQUE(21) KB_OPAQUE(22) KB_OPAQUE(23)
KB_OPAQUE(24) KB_OPAQUE(25) KB_OPAQUE(26) KB_OPAQUE(27) KB_OPAQUE(28) KB_OPAQUE(29) KB_OPAQUE(30) KB_OPAQUE(31)

namespace kb {

namespace {

using kodama::Error;

kodama::Status to_k(BT::NodeStatus s) {
  switch (s) {
    case BT::NodeStatus::SUCCESS: return kodama::Status::Success;
    case BT::NodeStatus::FAILURE: return kodama::Status::Failure;
    case BT::NodeStatus::RUNNING: return kodama::Status::Running;
    default: return kodama::Status::Idle;
  }
}
BT::NodeStatus to_b(kodama::Status s) { return s == kodama::Status::Success ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE; }

class BMock final : public BT::ActionNodeBase {
 public:
  BMock(const std::string& name, const BT::NodeConfig& c, const MockSpec& spec, SimClock& clock,
        std::vector<const char*>* trace, const KV& vars)
      : BT::ActionNodeBase(name, c), trace_(trace) {
    core_.spec = &spec;
    core_.clock = &clock;
    for (auto& p : spec.model->ports) {
      if (p.input && !p.output && c.input_ports.count(p.name)) ins_.push_back(&p);
      if (p.output && c.output_ports.count(p.name)) {
        const std::string& raw = c.output_ports.at(p.name);
        if (raw.empty()) continue;
        std::vector<std::string> given;
        for (auto& [k, v] : spec.b.outputs)
          if (k == p.name) given = v;
        with_type(p.type, [&]<class T>() {
          std::vector<T> vs;
          for (auto& g : given) vs.push_back(from_text<T>(g));
          if (vs.empty()) vs.push_back(T{});
          outs_.push_back([this, n = p.name, vs](size_t k) { (void)setOutput<T>(n, vs[std::min(k, vs.size() - 1)]); });
        });
      }
    }
    if (spec.b.wait == Behavior::Wait::Until) init_until(spec, vars);
  }

  BT::NodeStatus tick() override {
    count_leaf_tick(core_.spec->model->id);
    if (trace_) trace_->push_back(core_.spec->model->id.c_str());
    for (auto* p : ins_) with_type(p->type, [&]<class T>() { auto v = getInput<T>(p->name); consume(v); });
    kodama::Status s;
    if (!core_.step(s, [&] { return test_until(); })) return BT::NodeStatus::RUNNING;
    for (auto& o : outs_) o(done_);
    done_++;
    return to_b(s);
  }
  void halt() override {
    core_.halt();
    resetStatus();
  }

 private:
  // until の式は kodama の式言語で評価する。参照する値を毎回ここの Blackboard に写す
  void init_until(const MockSpec& spec, const KV& vars) {
    auto code = kodama::script::parse_condition(spec.b.until, spec.type + ".until");
    kodama::script::Env env;
    kodama::script::collect_vars(*code, [&](const std::string& n) {
      if (env.count(n)) return;
      const PortDef* port = nullptr;
      for (auto& p : spec.model->ports)
        if (p.name == n && p.input) port = &p;
      PortType t;
      if (port) {
        t = port->type;
      } else {
        bool found = false;
        for (auto& [k, v] : vars)
          if (k == n) t = var_type(v), found = true;
        if (!found) throw Error(spec.type + ".until: '" + n + "' is neither an input port nor a declared var");
      }
      with_type(t, [&]<class T>() {
        if constexpr (std::is_same_v<T, bool> || std::is_same_v<T, std::string> || std::is_arithmetic_v<T>) {
          using S = std::conditional_t<std::is_same_v<T, int> || std::is_same_v<T, unsigned>, int64_t, T>;
          auto* slot = shadow_.slot<S>(n);
          if (port) copy_.push_back([this, n, slot] {
              if (auto v = getInput<T>(n)) slot->value = (S)*v;
            });
          else copy_.push_back([this, n, slot] {
              T v{};
              if (config().blackboard->rootBlackboard()->get<T>(n, v)) slot->value = (S)v;  // vars はルートにある
            });
          env[n] = {kodama::script::type_of(kodama::script::slot_kind(*slot)), true};
        } else {
          throw Error(spec.type + ".until: '" + n + "' has a type expressions cannot use");
        }
      });
    });
    kodama::script::infer({code.get()}, env, true);
    prog_ = std::make_unique<kodama::script::Program>(kodama::script::Program::compile(*code, env, shadow_));
  }
  bool test_until() {
    for (auto& c : copy_) c();
    return prog_->test();
  }

  MockCore core_;
  std::vector<const PortDef*> ins_;
  std::vector<std::function<void(size_t)>> outs_;
  size_t done_ = 0;
  std::vector<std::function<void()>> copy_;
  kodama::Blackboard shadow_;
  std::unique_ptr<kodama::script::Program> prog_;
  std::vector<const char*>* trace_;
};

// 仮想時計モードの Delay / Timeout / Sleep（BT.CPP 本体はタイマースレッドで動くため差し替える）
class VDelay final : public BT::DecoratorNode {
 public:
  VDelay(const std::string& n, const BT::NodeConfig& c, SimClock& clk) : BT::DecoratorNode(n, c), clk_(clk) {}
  static BT::PortsList providedPorts() { return {BT::InputPort<unsigned>("delay_msec")}; }
  BT::NodeStatus tick() override {
    if (!started_) {
      started_ = true;
      until_ = clk_.now() + std::chrono::milliseconds(getInput<unsigned>("delay_msec").value());
    }
    if (clk_.now() < until_) return BT::NodeStatus::RUNNING;
    auto s = child_node_->executeTick();
    if (BT::isStatusCompleted(s)) {
      started_ = false;
      resetChild();
    }
    return s;
  }
  void halt() override {
    started_ = false;
    DecoratorNode::halt();
  }

 private:
  SimClock& clk_;
  bool started_ = false;
  kodama::Clock::time_point until_{};
};
class VTimeout final : public BT::DecoratorNode {
 public:
  VTimeout(const std::string& n, const BT::NodeConfig& c, SimClock& clk) : BT::DecoratorNode(n, c), clk_(clk) {}
  static BT::PortsList providedPorts() { return {BT::InputPort<unsigned>("msec")}; }
  BT::NodeStatus tick() override {
    if (!started_) {
      started_ = true;
      until_ = clk_.now() + std::chrono::milliseconds(getInput<unsigned>("msec").value());
    }
    if (clk_.now() >= until_) {
      started_ = false;
      haltChild();
      return BT::NodeStatus::FAILURE;
    }
    auto s = child_node_->executeTick();
    if (BT::isStatusCompleted(s)) {
      started_ = false;
      resetChild();
    }
    return s;
  }
  void halt() override {
    started_ = false;
    DecoratorNode::halt();
  }

 private:
  SimClock& clk_;
  bool started_ = false;
  kodama::Clock::time_point until_{};
};
class VSleep final : public BT::ActionNodeBase {
 public:
  VSleep(const std::string& n, const BT::NodeConfig& c, SimClock& clk) : BT::ActionNodeBase(n, c), clk_(clk) {}
  static BT::PortsList providedPorts() { return {BT::InputPort<unsigned>("msec")}; }
  BT::NodeStatus tick() override {
    if (!started_) {
      started_ = true;
      until_ = clk_.now() + std::chrono::milliseconds(getInput<unsigned>("msec").value());
    }
    if (clk_.now() < until_) return BT::NodeStatus::RUNNING;
    started_ = false;
    return BT::NodeStatus::SUCCESS;
  }
  void halt() override {
    started_ = false;
    resetStatus();
  }

 private:
  SimClock& clk_;
  bool started_ = false;
  kodama::Clock::time_point until_{};
};

class Cover final : public BT::StatusChangeLogger {
 public:
  explicit Cover(BT::TreeNode* root) : BT::StatusChangeLogger(root) {}
  void callback(BT::Duration, const BT::TreeNode& node, BT::NodeStatus, BT::NodeStatus) override { hit.insert(&node); }
  void flush() override {}
  std::set<const BT::TreeNode*> hit;
};

class BtEngine final : public Engine {
 public:
  BtEngine(const Scenario& sc, Model& model, const std::string& xml, SimClock& clock, RunResult& r, bool exact)
      : sc_(sc), clock_(clock), exact_(exact) {
    auto t0 = std::chrono::steady_clock::now();
    for (auto& [id, m] : model.nodes()) {
      if (m.category != "Action" && m.category != "Condition") continue;
      const NodeModel* mp = &m;
      BT::TreeNodeManifest man{m.category == "Condition" ? BT::NodeType::CONDITION : BT::NodeType::ACTION, id, {}, {}};
      for (auto& p : m.ports)
        with_type(p.type, [&]<class T>() {
          if (p.input && p.output) man.ports.insert(BT::BidirectionalPort<T>(p.name));
          else if (p.output) man.ports.insert(BT::OutputPort<T>(p.name));
          else man.ports.insert(BT::InputPort<T>(p.name));
        });
      factory_.registerBuilder(man, [this, mp, &r](const std::string& name, const BT::NodeConfig& c) {
        auto b2 = sc_.behavior_of(mp->id, [&](const std::string& k) -> const std::string* {
          if (auto it = c.input_ports.find(k); it != c.input_ports.end()) return &it->second;
          if (auto it = c.output_ports.find(k); it != c.output_ports.end()) return &it->second;
          return nullptr;
        });
        MockSpec* sp = specs_.emplace_back(std::make_unique<MockSpec>(MockSpec{mp->id, mp, std::move(b2)})).get();
        return std::make_unique<BMock>(name, c, *sp, clock_, &r.trace, sc_.vars);
      });
    }
    if (clock.virt) {
      auto reg = [&]<class N>(const char* id, BT::NodeType nt) {
        BT::TreeNodeManifest man{nt, id, N::providedPorts(), {}};
        factory_.registerBuilder(man, [this](const std::string& name, const BT::NodeConfig& c) {
          return std::make_unique<N>(name, c, clock_);
        });
      };
      reg.template operator()<VDelay>("KbDelay", BT::NodeType::DECORATOR);
      reg.template operator()<VTimeout>("KbTimeout", BT::NodeType::DECORATOR);
      reg.template operator()<VSleep>("KbSleep", BT::NodeType::ACTION);
    }
    factory_.registerBehaviorTreeFromText(xml);
    bb_ = BT::Blackboard::create();
    for (auto& [name, spec] : sc.vars) {
      PortType t = var_type(spec);
      auto eq = spec.find('=');
      std::string init = eq == std::string::npos ? "" : spec.substr(eq + 1);
      while (!init.empty() && init.front() == ' ') init.erase(0, 1);
      set_var(name, t, init, eq != std::string::npos);
    }
    tree_ = factory_.createTree(sc.main, bb_);
    cover_ = std::make_unique<Cover>(tree_.rootNode());
    r.build_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }

  void apply(const std::string& key, const std::string& value) override {
    for (auto& [name, spec] : sc_.vars)
      if (name == key) return set_var(name, var_type(spec), value, true);
    throw Error("input '" + key + "' is not declared in vars");
  }
  // tickOnce は Running のたびに起床シグナルを 0ms 待つ（条件変数のシステムコール）。exactly は待たない
  kodama::Status tick() override { return to_k(exact_ ? tree_.tickExactlyOnce() : tree_.tickOnce()); }

  void finish(RunResult& r) override {
    std::set<std::string> names, unreached;
    size_t n = 0;
    tree_.applyVisitor(std::function<void(const BT::TreeNode*)>([&](const BT::TreeNode* node) {
      n++;
      if (cover_->hit.count(node)) {
        names.insert(node->registrationName());
        names.insert(node->name());
        if (auto* st = dynamic_cast<const BT::SubTreeNode*>(node)) names.insert(st->subtreeID());
      } else if (node->type() == BT::NodeType::ACTION || node->type() == BT::NodeType::CONDITION) {
        unreached.insert(node->fullPath());
      }
    }));
    r.nodes = n;
    r.reached_nodes = cover_->hit.size();
    r.reached_names.assign(names.begin(), names.end());
    r.unreached.assign(unreached.begin(), unreached.end());
  }

 private:
  void set_var(const std::string& name, const PortType& t, const std::string& v, bool has) {
    switch (t.vt) {
      case VT::Bool: bb_->set(name, has ? from_text<bool>(v) : false); break;
      case VT::Int: bb_->set(name, has ? from_text<int>(v) : 0); break;
      case VT::Double: bb_->set(name, has ? from_text<double>(v) : 0.0); break;
      default: bb_->set(name, v); break;
    }
  }

  const Scenario& sc_;
  SimClock& clock_;
  BT::BehaviorTreeFactory factory_;
  std::vector<std::unique_ptr<MockSpec>> specs_;
  BT::Blackboard::Ptr bb_;
  BT::Tree tree_;
  std::unique_ptr<Cover> cover_;
  bool exact_;
};

}  // namespace

std::unique_ptr<Engine> make_btcpp(const Scenario& sc, Model& model, const std::string& xml, SimClock& clock, RunResult& r,
                                   bool exact) {
  return std::make_unique<BtEngine>(sc, model, xml, clock, r, exact);
}

}  // namespace kb
