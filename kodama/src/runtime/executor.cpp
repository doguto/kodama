#include "kodama/detail/runtime/executor.hpp"

#include "runtime/node.hpp"

namespace kodama {

using runtime::no_child;
using runtime::NodeResult;

Executor::Executor(const TreeDefinition& definition, Context& context) : definition_(definition), context_(context) {
  status_.assign(definition.size(), Status::Idle);

  // 容量を根から葉までの最長チェーンにしておき、tick 中の確保をなくす
  strands_.assign(definition.strand_count, {});
  for (auto& strand : strands_) {
    strand.path.reserve(definition.max_depth);
    strand.checkpoints.reserve(definition.max_depth);
  }
}

Executor::~Executor() = default;

void Executor::set_nodes(std::vector<std::unique_ptr<runtime::Node>> nodes) { nodes_ = std::move(nodes); }

Status Executor::run(Strand& strand, const uint32_t root) {
  bool action_ticked = false;
  NodeResult result = runtime::push_child(root);

  if (!strand.path.empty()) {
    bool interrupted = false;

    for (size_t checkpoint_index = 0; checkpoint_index < strand.checkpoints.size(); checkpoint_index++) {
      const uint32_t position = strand.checkpoints[checkpoint_index];
      result = nodes_[strand.path[position]]->tick(context_);
      if (result.status == Status::Running && result.next_child == no_child) continue;

      truncate(strand, position + 1);
      interrupted = true;
      break;
    }

    if (!interrupted) {
      runtime::Node& tip = *nodes_[strand.path.back()];
      action_ticked = tip.uses_action;
      result = tip.tick(context_);
    }
  }

  for (;;) {
    if (result.next_child != no_child) {
      const uint32_t index = result.next_child;
      runtime::Node& node = *nodes_[index];

      if (node.need_check) strand.checkpoints.push_back(static_cast<uint32_t>(strand.path.size()));
      strand.path.push_back(index);
      set(index, Status::Running);

      if (node.uses_action) {
        // 次の tick に先端として tick() する
        if (action_ticked) return Status::Running;
        action_ticked = true;
      }

      result = node.tick(context_);
      continue;
    }

    if (result.status == Status::Running) return Status::Running;

    pop(strand, result.status);
    if (strand.path.empty()) return result.status;
    result = nodes_[strand.path.back()]->next(result.status);
  }
}

void Executor::truncate(Strand& strand, const size_t length) {
  while (strand.path.size() > length) {
    nodes_[strand.path.back()]->halt();
    pop(strand, Status::Idle);
  }
}

void Executor::pop(Strand& strand, const Status status) {
  const uint32_t tip = strand.path.back();
  strand.path.pop_back();

  if (!strand.checkpoints.empty() && strand.checkpoints.back() == strand.path.size()) strand.checkpoints.pop_back();

  set(tip, status);
}

Status Executor::child_tick(const uint32_t node) { return run(strands_[definition_.child_strands[node]], definition_.first_child(node)); }

void Executor::child_halt(const uint32_t node) { truncate(strands_[definition_.child_strands[node]], 0); }

}  // namespace kodama
