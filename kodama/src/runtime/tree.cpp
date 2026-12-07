#include "kodama/tree.hpp"

namespace kodama {

namespace {

// 最初に確保する領域の、1ノードあたりの見込み。足りなければ次の塊を確保する
constexpr size_t expected_node_size = 64;

}  // namespace

Tree::Tree(const size_t node_count, const uint32_t max_depth, std::shared_ptr<Blackboard> blackboard)
    : blackboard_(std::move(blackboard)),
      node_memory_(node_count * expected_node_size),
      max_depth_(max_depth),
      main_(*this) {}

void Tree::initialize() { main_.set_root_node(0); }

void Tree::halt() { main_.halt(); }

bool Tree::sleep(const std::chrono::microseconds duration) { return waker_.sleep(duration); }

void Tree::wake() { waker_.wake(); }

size_t Tree::size() const { return nodes_.size(); }

const std::vector<uint32_t>& Tree::running_path() const { return main_.path(); }

void Tree::set_clock(const Context::ClockFunction function, void* argument) { context_.set_clock(function, argument); }

}  // namespace kodama
