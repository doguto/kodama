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
  inline kodama_bench::Opaque<N> BT::convertFromString<kodama_bench::Opaque<N>>(BT::StringView) { return {}; }

KB_OPAQUE(0) KB_OPAQUE(1) KB_OPAQUE(2) KB_OPAQUE(3) KB_OPAQUE(4) KB_OPAQUE(5) KB_OPAQUE(6) KB_OPAQUE(7)
KB_OPAQUE(8) KB_OPAQUE(9) KB_OPAQUE(10) KB_OPAQUE(11) KB_OPAQUE(12) KB_OPAQUE(13) KB_OPAQUE(14) KB_OPAQUE(15)
KB_OPAQUE(16) KB_OPAQUE(17) KB_OPAQUE(18) KB_OPAQUE(19) KB_OPAQUE(20) KB_OPAQUE(21) KB_OPAQUE(22) KB_OPAQUE(23)
KB_OPAQUE(24) KB_OPAQUE(25) KB_OPAQUE(26) KB_OPAQUE(27) KB_OPAQUE(28) KB_OPAQUE(29) KB_OPAQUE(30) KB_OPAQUE(31)

namespace kodama_bench {

namespace {

using kodama::Error;

kodama::Status to_kodama(BT::NodeStatus status) {
  switch (status) {
    case BT::NodeStatus::SUCCESS: return kodama::Status::Success;
    case BT::NodeStatus::FAILURE: return kodama::Status::Failure;
    case BT::NodeStatus::RUNNING: return kodama::Status::Running;
    default: return kodama::Status::Idle;
  }
}

BT::NodeStatus to_btcpp(kodama::Status status) {
  return status == kodama::Status::Success ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
}

class BtcppMock final : public BT::ActionNodeBase {
 public:
  BtcppMock(
      const std::string& name,
      const BT::NodeConfig& config,
      const MockSpecification& specification,
      SimulatedClock& clock,
      std::vector<const char*>* trace,
      const KeyValues& variables)
      : BT::ActionNodeBase(name, config), trace_(trace) {
    core_.specification = &specification;
    core_.clock = &clock;

    for (auto& port : specification.model->ports) {
      if (port.input && !port.output && config.input_ports.count(port.name)) inputs_.push_back(&port);
      if (!port.output || !config.output_ports.count(port.name)) continue;

      const std::string& raw = config.output_ports.at(port.name);
      if (raw.empty()) continue;

      std::vector<std::string> given;
      for (auto& [port_name, port_value] : specification.behavior.outputs)
        if (port_name == port.name) given = port_value;

      with_type(port.type, [&]<class T>() {
        std::vector<T> values;
        for (auto& item : given) values.push_back(from_text<T>(item));
        if (values.empty()) values.push_back(T{});

        output_writers_.push_back([this, port_name = port.name, values](size_t index) {
          (void)setOutput<T>(port_name, values[std::min(index, values.size() - 1)]);
        });
      });
    }

    if (specification.behavior.wait == Behavior::Wait::Until) initialize_until(specification, variables);
  }

  BT::NodeStatus tick() override {
    count_leaf_tick(core_.specification->model->id);
    if (trace_) trace_->push_back(core_.specification->model->id.c_str());

    for (auto* port : inputs_) {
      with_type(port->type, [&]<class T>() {
        auto port_value = getInput<T>(port->name);
        consume(port_value);
      });
    }

    kodama::Status status;
    if (!core_.step(status, [&] { return test_until(); })) return BT::NodeStatus::RUNNING;

    for (auto& write_output : output_writers_) write_output(done_);
    done_++;
    return to_btcpp(status);
  }

  void halt() override {
    core_.halt();
    resetStatus();
  }

 private:
  // until の式は kodama の式言語で評価する。参照する値を毎回ここの Blackboard に写す
  void initialize_until(const MockSpecification& specification, const KeyValues& variables) {
    auto code = kodama::script::parse_condition(specification.behavior.until, specification.type + ".until");
    kodama::script::Environment environment;

    kodama::script::collect_variables(*code, [&](const std::string& variable_name) {
      if (environment.count(variable_name)) return;

      const PortDefinition* port = nullptr;
      for (auto& port_definition : specification.model->ports)
        if (port_definition.name == variable_name && port_definition.input) port = &port_definition;

      PortType type;
      if (port) {
        type = port->type;
      } else {
        bool found = false;
        for (auto& [port_name, port_value] : variables) {
          if (port_name == variable_name) {
            type = variable_type(port_value);
            found = true;
          }
        }
        if (!found) {
          throw Error(specification.type + ".until: '" + variable_name + "' is neither an input port nor a declared variable");
        }
      }

      with_type(type, [&]<class T>() {
        if constexpr (std::is_same_v<T, bool> || std::is_same_v<T, std::string> || std::is_arithmetic_v<T>) {
          using S = std::conditional_t<std::is_same_v<T, int> || std::is_same_v<T, unsigned>, int64_t, T>;
          auto* slot = shadow_.slot<S>(variable_name);

          if (port) {
            copy_.push_back([this, variable_name, slot] {
              if (auto port_value = getInput<T>(variable_name)) slot->value = (S)*port_value;
            });
          } else {
            // variables はルートにある
            copy_.push_back([this, variable_name, slot] {
              T port_value{};
              if (config().blackboard->rootBlackboard()->get<T>(variable_name, port_value)) slot->value = (S)port_value;
            });
          }

          environment[variable_name] = {kodama::script::type_of(kodama::script::slot_kind(*slot)), true};
        } else {
          throw Error(specification.type + ".until: '" + variable_name + "' has a type expressions cannot use");
        }
      });
    });

    kodama::script::infer({code.get()}, environment, true);
    program_ = std::make_unique<kodama::script::Program>(kodama::script::Program::compile(*code, environment, shadow_));
  }

  bool test_until() {
    for (auto& copy_input : copy_) copy_input();
    return program_->test();
  }

  MockCore core_;
  std::vector<const PortDefinition*> inputs_;
  std::vector<std::function<void(size_t)>> output_writers_;
  size_t done_ = 0;
  std::vector<std::function<void()>> copy_;
  kodama::Blackboard shadow_;
  std::unique_ptr<kodama::script::Program> program_;
  std::vector<const char*>* trace_;
};

// 仮想時計モードの Delay / Timeout / Sleep（BT.CPP 本体はタイマースレッドで動くため差し替える）
class VirtualDelay final : public BT::DecoratorNode {
 public:
  VirtualDelay(const std::string& name, const BT::NodeConfig& config, SimulatedClock& clock)
      : BT::DecoratorNode(name, config), clock_(clock) {}

  static BT::PortsList providedPorts() { return {BT::InputPort<unsigned>("delay_msec")}; }

  BT::NodeStatus tick() override {
    if (!started_) {
      started_ = true;
      until_ = clock_.now() + std::chrono::milliseconds(getInput<unsigned>("delay_msec").value());
    }

    if (clock_.now() < until_) return BT::NodeStatus::RUNNING;

    auto status = child_node_->executeTick();
    if (BT::isStatusCompleted(status)) {
      started_ = false;
      resetChild();
    }
    return status;
  }

  void halt() override {
    started_ = false;
    DecoratorNode::halt();
  }

 private:
  SimulatedClock& clock_;
  bool started_ = false;
  kodama::Clock::time_point until_{};
};

class VirtualTimeout final : public BT::DecoratorNode {
 public:
  VirtualTimeout(const std::string& name, const BT::NodeConfig& config, SimulatedClock& clock)
      : BT::DecoratorNode(name, config), clock_(clock) {}

  static BT::PortsList providedPorts() { return {BT::InputPort<unsigned>("msec")}; }

  BT::NodeStatus tick() override {
    if (!started_) {
      started_ = true;
      until_ = clock_.now() + std::chrono::milliseconds(getInput<unsigned>("msec").value());
    }

    if (clock_.now() >= until_) {
      started_ = false;
      haltChild();
      return BT::NodeStatus::FAILURE;
    }

    auto status = child_node_->executeTick();
    if (BT::isStatusCompleted(status)) {
      started_ = false;
      resetChild();
    }
    return status;
  }

  void halt() override {
    started_ = false;
    DecoratorNode::halt();
  }

 private:
  SimulatedClock& clock_;
  bool started_ = false;
  kodama::Clock::time_point until_{};
};

class VirtualSleep final : public BT::ActionNodeBase {
 public:
  VirtualSleep(const std::string& name, const BT::NodeConfig& config, SimulatedClock& clock)
      : BT::ActionNodeBase(name, config), clock_(clock) {}

  static BT::PortsList providedPorts() { return {BT::InputPort<unsigned>("msec")}; }

  BT::NodeStatus tick() override {
    if (!started_) {
      started_ = true;
      until_ = clock_.now() + std::chrono::milliseconds(getInput<unsigned>("msec").value());
    }

    if (clock_.now() < until_) return BT::NodeStatus::RUNNING;

    started_ = false;
    return BT::NodeStatus::SUCCESS;
  }

  void halt() override {
    started_ = false;
    resetStatus();
  }

 private:
  SimulatedClock& clock_;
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

class BtcppEngine final : public Engine {
 public:
  BtcppEngine(const Scenario& scenario, Model& model, const std::string& xml, SimulatedClock& clock, RunResult& result, bool exact)
      : scenario_(scenario), clock_(clock), exact_(exact) {
    auto started_at = std::chrono::steady_clock::now();

    for (auto& [id, model_entry] : model.nodes()) {
      if (model_entry.category != "Action" && model_entry.category != "Condition") continue;

      const NodeModel* node_model = &model_entry;
      const auto node_type = model_entry.category == "Condition" ? BT::NodeType::CONDITION : BT::NodeType::ACTION;
      BT::TreeNodeManifest manifest{node_type, id, {}, {}};

      for (auto& port : model_entry.ports) {
        with_type(port.type, [&]<class T>() {
          if (port.input && port.output) manifest.ports.insert(BT::BidirectionalPort<T>(port.name));
          else if (port.output) manifest.ports.insert(BT::OutputPort<T>(port.name));
          else manifest.ports.insert(BT::InputPort<T>(port.name));
        });
      }

      factory_.registerBuilder(manifest, [this, node_model, &result](const std::string& name, const BT::NodeConfig& config) {
        auto behavior = scenario_.behavior_of(node_model->id, [&](const std::string& port_name) -> const std::string* {
          if (auto found = config.input_ports.find(port_name); found != config.input_ports.end()) return &found->second;
          if (auto found = config.output_ports.find(port_name); found != config.output_ports.end()) return &found->second;
          return nullptr;
        });

        auto& specification = specifications_.emplace_back(
            std::make_unique<MockSpecification>(MockSpecification{node_model->id, node_model, std::move(behavior)}));

        return std::make_unique<BtcppMock>(name, config, *specification, clock_, &result.trace, scenario_.variables);
      });
    }

    if (clock.is_virtual) {
      auto register_type = [&]<class N>(const char* id, BT::NodeType node_type) {
        BT::TreeNodeManifest manifest{node_type, id, N::providedPorts(), {}};
        factory_.registerBuilder(manifest, [this](const std::string& name, const BT::NodeConfig& config) {
          return std::make_unique<N>(name, config, clock_);
        });
      };

      register_type.template operator()<VirtualDelay>("KodamaBenchDelay", BT::NodeType::DECORATOR);
      register_type.template operator()<VirtualTimeout>("KodamaBenchTimeout", BT::NodeType::DECORATOR);
      register_type.template operator()<VirtualSleep>("KodamaBenchSleep", BT::NodeType::ACTION);
    }

    factory_.registerBehaviorTreeFromText(xml);

    blackboard_ = BT::Blackboard::create();
    for (auto& [name, specification] : scenario.variables) {
      PortType type = variable_type(specification);

      auto equal_position = specification.find('=');
      std::string initial_value = equal_position == std::string::npos ? "" : specification.substr(equal_position + 1);
      while (!initial_value.empty() && initial_value.front() == ' ') initial_value.erase(0, 1);

      set_variable(name, type, initial_value, equal_position != std::string::npos);
    }

    tree_ = factory_.createTree(scenario.main, blackboard_);
    cover_ = std::make_unique<Cover>(tree_.rootNode());

    result.build_milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started_at).count();
  }

  void apply(const std::string& key, const std::string& value) override {
    for (auto& [name, specification] : scenario_.variables)
      if (name == key) return set_variable(name, variable_type(specification), value, true);

    throw Error("input '" + key + "' is not declared in variables");
  }

  // tickOnce は Running のたびに起床シグナルを 0ms 待つ（条件変数のシステムコール）。exactly は待たない
  kodama::Status tick() override { return to_kodama(exact_ ? tree_.tickExactlyOnce() : tree_.tickOnce()); }

  void finish(RunResult& result) override {
    std::set<std::string> names, unreached;
    size_t variable_name = 0;

    tree_.applyVisitor(std::function<void(const BT::TreeNode*)>([&](const BT::TreeNode* node) {
      variable_name++;

      if (cover_->hit.count(node)) {
        names.insert(node->registrationName());
        names.insert(node->name());
        if (auto* subtree = dynamic_cast<const BT::SubTreeNode*>(node)) names.insert(subtree->subtreeID());
      } else if (node->type() == BT::NodeType::ACTION || node->type() == BT::NodeType::CONDITION) {
        unreached.insert(node->fullPath());
      }
    }));

    result.nodes = variable_name;
    result.reached_nodes = cover_->hit.size();
    result.reached_names.assign(names.begin(), names.end());
    result.unreached.assign(unreached.begin(), unreached.end());
  }

 private:
  void set_variable(const std::string& name, const PortType& type, const std::string& port_value, bool has) {
    switch (type.value_type) {
      case ValueType::Boolean: blackboard_->set(name, has ? from_text<bool>(port_value) : false); break;
      case ValueType::Integer: blackboard_->set(name, has ? from_text<int>(port_value) : 0); break;
      case ValueType::Double: blackboard_->set(name, has ? from_text<double>(port_value) : 0.0); break;
      default: blackboard_->set(name, port_value); break;
    }
  }

  const Scenario& scenario_;
  SimulatedClock& clock_;
  BT::BehaviorTreeFactory factory_;
  std::vector<std::unique_ptr<MockSpecification>> specifications_;
  BT::Blackboard::Ptr blackboard_;
  BT::Tree tree_;
  std::unique_ptr<Cover> cover_;
  bool exact_;
};

}  // namespace

std::unique_ptr<Engine> make_btcpp(
    const Scenario& scenario, Model& model, const std::string& xml, SimulatedClock& clock, RunResult& result, bool exact) {
  return std::make_unique<BtcppEngine>(scenario, model, xml, clock, result, exact);
}

}  // namespace kodama_bench
