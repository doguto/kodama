#pragma once
#include <behaviortree_cpp/bt_factory.h>

namespace btcpp_engine {

// bench/README.md に挙げた葉ノードを登録する
void register_nodes(BT::BehaviorTreeFactory& factory);

}  // namespace btcpp_engine
