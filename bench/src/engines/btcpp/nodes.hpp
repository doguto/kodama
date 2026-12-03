#pragma once
#include <behaviortree_cpp/bt_factory.h>

namespace btcpp_engine {

// common/tree_spec.hpp に挙げた葉ノードを登録済みのファクトリ
BT::BehaviorTreeFactory& factory();

}  // namespace btcpp_engine
