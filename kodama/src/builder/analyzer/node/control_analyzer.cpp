#include "builder/analyzer/node/control_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node_analyzer.hpp"

namespace kodama::builder {

namespace {

// しきい値は 1 から子の数まで。範囲の外だと、決着が付かないか、tick する前に決まってしまう
void check_parallel_thresholds(const xml::Element& element, const ControlSpecification& specification, const ControlParameters& parameters) {
  const int32_t child_count = (int32_t)element.children.size();

  auto check = [&](const char* attribute, int32_t value, int32_t default_value) {
    int32_t threshold = value > 0 ? value : value < 0 ? child_count + value + 1 : default_value;
    if (threshold < 1 || threshold > child_count) {
      fail(element, "<" + element.name + "> " + attribute + "=" + std::to_string(value) + " must be between 1 and the number of children (" +
                        std::to_string(child_count) + ")");
    }
  };

  if (specification.kind == Kind::ParallelAll) {
    check(specification.first_parameter, parameters.first, 1);
    return;
  }
  check(specification.first_parameter, parameters.first, child_count);
  check(specification.second_parameter, parameters.second, 1);
}

}  // namespace

std::unique_ptr<ir::Node> ControlAnalyzer::analyze(
    const xml::Element& element, const ControlSpecification& specification, const std::string& name) {
  const ControlParameters parameters = read_parameters(element, specification);
  if (element.children.empty()) fail(element, "<" + element.name + "> must have at least one child");

  auto out = std::make_unique<ir::Control>();
  out->name = name;
  out->location = element.location;
  out->kind = specification.kind;
  out->parameter = parameters.first;
  out->second_parameter = parameters.second;
  for (auto& child : element.children) out->children.push_back(NodeAnalyzer(context_).analyze(child));

  if (is_parallel(specification.kind)) check_parallel_thresholds(element, specification, parameters);
  return out;
}

}  // namespace kodama::builder
