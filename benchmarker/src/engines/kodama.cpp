#include <kodama/kodama.hpp>
#include <kodama/script/check.hpp>
#include <kodama/script/parser.hpp>
#include <kodama/script/program.hpp>

#include <set>

#include "engines/engine.hpp"
#include "model/values.hpp"

namespace kodama {

template <int N>
struct Parse<kodama_bench::Opaque<N>> {
  static kodama_bench::Opaque<N> from(std::string_view) { return {}; }
};

}  // namespace kodama

namespace kodama_bench {

namespace {

using namespace kodama;

void set_text(SlotBase* slot, const std::string& text) {
  using script::SlotKind;

  switch (script::slot_kind(*slot)) {
    case SlotKind::Boolean:
      static_cast<Slot<bool>*>(slot)->value = from_text<bool>(text);
      break;
    case SlotKind::Integer32:
      static_cast<Slot<int32_t>*>(slot)->value = from_text<int32_t>(text);
      break;
    case SlotKind::Integer64:
      static_cast<Slot<int64_t>*>(slot)->value = from_text<int64_t>(text);
      break;
    case SlotKind::UnsignedInteger32:
      static_cast<Slot<uint32_t>*>(slot)->value = from_text<uint32_t>(text);
      break;
    case SlotKind::Double:
      static_cast<Slot<double>*>(slot)->value = from_text<double>(text);
      break;
    case SlotKind::Float:
      static_cast<Slot<float>*>(slot)->value = from_text<float>(text);
      break;
    case SlotKind::String:
      static_cast<Slot<std::string>*>(slot)->value = text;
      break;
    case SlotKind::None:
      throw Error("cannot set a value of this type from a scenario");
  }

  slot->bump();
}

class KodamaMock final : public Leaf {
 public:
  KodamaMock(Binder& binder, const MockSpecification& specification, SimulatedClock& clock, std::vector<const char*>* trace)
      : trace_(trace) {
    core_.specification = &specification;
    core_.clock = &clock;

    for (auto& port : specification.model->ports) {
      if (!binder.has(port.name)) continue;

      const std::string raw = *binder.attribute(port.name);

      if (port.input && !port.output) {
        with_type(port.type, [&]<class T>() { inputs_.push_back({&binder.in<T>(port.name).get(), &port.type}); });
        attributes_.emplace_back(port.name, raw);
        types_.push_back(&port.type);
        continue;
      }

      const bool keyed = raw.size() >= 2 && raw.front() == '{';
      if (!keyed) continue;

      std::vector<std::string> given;
      for (auto& [output_name, output_values] : specification.behavior.outputs)
        if (output_name == port.name) given = output_values;

      with_type(port.type, [&]<class T>() {
        auto out = binder.out<T>(port.name);

        std::vector<T> values;
        for (auto& item : given) values.push_back(from_text<T>(item));
        if (values.empty()) values.push_back(T{});

        output_writers_.push_back([out, values](size_t index) mutable { out.set(values[std::min(index, values.size() - 1)]); });
      });
    }
  }

  // 全スロットがそろってからでないと型が決まらないので、Tree の生成後に until をコンパイルする
  void initialize(Blackboard& blackboard, const std::string& file) {
    const auto& behavior = core_.specification->behavior;
    if (behavior.wait != Behavior::Wait::Until) return;

    auto code = script::parse_condition(behavior.until, file + " (" + core_.specification->type + ".until)");

    std::function<void(script::Expression&)> remap = [&](script::Expression& expression) {
      for (auto& child : expression.children) remap(child);
      if (expression.operation != script::Operation::Variable) return;

      for (size_t index = 0; index < attributes_.size(); index++) {
        if (attributes_[index].first != expression.text) continue;

        const std::string& raw = attributes_[index].second;
        if (raw.size() >= 2 && raw.front() == '{' && raw.back() == '}') {
          expression.text = raw.substr(1, raw.size() - 2);
          return;
        }

        // リテラルのポートは定数
        expression.operation = script::Operation::Literal;
        switch (types_[index]->value_type) {
          case ValueType::Boolean:
            expression.literal_type = script::Type::Boolean;
            expression.boolean = from_text<bool>(raw);
            break;
          case ValueType::Integer:
          case ValueType::UnsignedInteger:
            expression.literal_type = script::Type::Integer;
            expression.integer = from_text<int64_t>(raw);
            break;
          case ValueType::Double:
            expression.literal_type = script::Type::Double;
            expression.number = from_text<double>(raw);
            break;
          default:
            expression.literal_type = script::Type::String;
            expression.text = raw;
            break;
        }
        return;
      }
    };
    remap(code->condition);

    script::Environment environment;
    script::collect_variables(*code, [&](const std::string& name) {
      SlotBase* slot = blackboard.find(name);
      if (!slot) {
        throw Error(core_.specification->type + ".until: '" + name + "' is neither an input port nor a declared variable");
      }
      environment[name] = {script::type_of(script::slot_kind(*slot)), true};
    });

    script::infer({code.get()}, environment, true);
    program_ = std::make_unique<script::Program>(script::Program::compile(*code, environment, blackboard));
  }

  Status tick(Context&) override {
    count_leaf_tick(core_.specification->model->id);
    if (trace_) trace_->push_back(core_.specification->model->id.c_str());

    for (auto& input : inputs_) {
      with_type(*input.type, [&]<class T>() { consume(*static_cast<const T*>(input.pointer)); });
    }

    Status status;
    if (!core_.step(status, [&] { return program_->test(); })) return Status::Running;

    if (log_leaves) {
      auto now_seconds = std::chrono::duration<double>(core_.clock->now().time_since_epoch()).count() - 3600.0;
      std::printf(
          "  %9.3fs  %-8s %s\n",
          now_seconds,
          status == Status::Success ? "Success" : "Failure",
          core_.specification->model->id.c_str());
    }

    for (auto& write_output : output_writers_) write_output(done_);
    done_++;
    return status;
  }

  void halt() override { core_.halt(); }

 private:
  struct In {
    const void* pointer;
    const PortType* type;
  };

  MockCore core_;
  std::vector<In> inputs_;
  std::vector<std::function<void(size_t)>> output_writers_;
  size_t done_ = 0;
  std::vector<std::pair<std::string, std::string>> attributes_;
  std::vector<const PortType*> types_;
  std::unique_ptr<script::Program> program_;
  std::vector<const char*>* trace_;
};

struct Cover final : Tracer {
  std::vector<uint8_t> hit;

  void on_status(uint32_t node, Status, Status, const Context&) override { hit[node] = 1; }
};

class KodamaEngine final : public Engine {
 public:
  KodamaEngine(const Scenario& scenario, Model& model, const std::string& xml, SimulatedClock& clock, RunResult& result)
      : clock_(clock) {
    auto started_at = std::chrono::steady_clock::now();
    auto file = TreeFile::parse(xml, scenario.main + " (converted)");

    for (auto& [id, model_entry] : model.nodes()) {
      if (model_entry.category != "Action" && model_entry.category != "Condition") continue;

      const NodeModel* node_model = &model_entry;
      registry_.add(id, [this, node_model, &scenario, &result](Binder& binder) -> std::unique_ptr<Leaf> {
        auto behavior = scenario.behavior_of(node_model->id, [&](const std::string& key) { return binder.attribute(key); });
        auto& specification = specifications_.emplace_back(
            std::make_unique<MockSpecification>(MockSpecification{node_model->id, node_model, std::move(behavior)}));

        auto created = std::make_unique<KodamaMock>(binder, *specification, clock_, &result.trace);
        mocks_.push_back(created.get());
        return created;
      });
    }

    tree_ = std::make_unique<Tree>(file.get(scenario.main), registry_);
    for (auto* mock : mocks_) mock->initialize(tree_->blackboard(), scenario.path);

    if (clock.is_virtual) {
      tree_->set_clock([](void* core) { return static_cast<SimulatedClock*>(core)->virtual_time; }, &clock_);
    }

    cover_.hit.assign(tree_->size(), 0);
    tree_->set_tracer(&cover_);

    result.build_milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started_at).count();
  }

  void apply(const std::string& key, const std::string& value) override {
    SlotBase* slot = tree_->blackboard().find(key);
    if (!slot) throw Error("input '" + key + "' is not a key of the tree (declare it in variables)");

    set_text(slot, value);
  }

  Status tick() override { return tree_->tick(); }

  void after_tick(double seconds, RunResult& result) override {
    // 実行中の葉がどの SubTree の中にいるか
    const auto& path = tree_->running_path();
    std::string where;
    if (!path.empty()) {
      const std::string& name = tree_->names()[path.back()];
      auto slash = name.rfind('/');
      where = slash == std::string::npos ? "(top)" : name.substr(0, slash);
    }

    if (result.timeline.empty() || result.timeline.back().second != where) result.timeline.emplace_back(seconds, where);
  }

  void finish(RunResult& result) override {
    result.nodes = tree_->size();

    std::set<std::string> names, unreached;
    for (uint32_t node_index = 0; node_index < tree_->size(); node_index++) {
      const std::string& name = tree_->names()[node_index];

      if (cover_.hit[node_index]) {
        result.reached_nodes++;
        names.insert(name);

        for (size_t separator = name.find('/'); separator != std::string::npos; separator = name.find('/', separator + 1)) {
          names.insert(name.substr(0, separator));
        }

        auto slash = name.rfind('/');
        names.insert(slash == std::string::npos ? name : name.substr(slash + 1));
      } else if (tree_->definition().nodes[node_index].kind == Kind::Leaf) {
        unreached.insert(name);
      }
    }

    result.reached_names.assign(names.begin(), names.end());
    result.unreached.assign(unreached.begin(), unreached.end());
  }

 private:
  SimulatedClock& clock_;
  Registry registry_;
  std::vector<std::unique_ptr<MockSpecification>> specifications_;
  std::vector<KodamaMock*> mocks_;
  std::unique_ptr<Tree> tree_;
  Cover cover_;
};

}  // namespace

std::unique_ptr<Engine> make_kodama(
    const Scenario& scenario, Model& model, const std::string& kodama_xml, SimulatedClock& clock, RunResult& result) {
  return std::make_unique<KodamaEngine>(scenario, model, kodama_xml, clock, result);
}

}  // namespace kodama_bench
