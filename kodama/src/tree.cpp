#include "kodama/tree.hpp"

#include <utility>

namespace kodama {

namespace {
// Leaf constructors receive a Binder that records input slots and purity here
// before the real leaf object exists.
struct Staging final : Leaf {
  Status tick(Ctx&) override { return Status::Failure; }
};
}  // namespace

Tree::Tree(std::shared_ptr<const TreeDef> def, const Registry& registry, std::shared_ptr<Blackboard> bb)
    : def_(std::move(def)), bb_(std::move(bb)) {
  if (!def_) throw Error("null tree definition");
  leaves_.reserve(def_->leaves.size());
  for (uint32_t i = 0; i < def_->size(); i++) {
    const Node& n = def_->nodes[i];
    if (n.kind != Kind::Leaf) continue;
    const LeafSpec& spec = def_->leaves[n.leaf];
    const auto* make = registry.find(spec.type);
    if (!make) throw Error(def_->names[i] + ": unknown node type '" + spec.type + "'");
    Staging staging;
    Binder b(*bb_, spec.attrs, &staging);
    std::unique_ptr<Leaf> leaf;
    try {
      leaf = (*make)(b);
    } catch (const Error& e) {
      throw Error(def_->names[i] + ": " + e.what());
    }
    leaf->deps = std::move(staging.deps);
    leaf->pure = leaf->pure || staging.pure;
    leaves_.push_back(std::move(leaf));
  }
  inv_.init(*def_, leaves_);
  exec_ = std::make_unique<Executor>(*def_, leaves_, inv_, ctx_);
}

}  // namespace kodama
