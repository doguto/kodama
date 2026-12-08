#include "engines/bt_cc/tree.hpp"

#include <chrono>
#include <string>

#include "engines/bt_cc/nodes/alternate.hpp"
#include "engines/bt_cc/nodes/charge.hpp"
#include "engines/bt_cc/nodes/counter.hpp"
#include "engines/bt_cc/nodes/finish_delivery.hpp"
#include "engines/bt_cc/nodes/grasp.hpp"
#include "engines/bt_cc/nodes/is_battery_low.hpp"
#include "engines/bt_cc/nodes/is_positive.hpp"
#include "engines/bt_cc/nodes/move_to.hpp"
#include "engines/bt_cc/nodes/noop.hpp"
#include "engines/bt_cc/nodes/read_integer.hpp"
#include "engines/bt_cc/nodes/restart_after_interruption.hpp"
#include "engines/bt_cc/nodes/running.hpp"
#include "engines/bt_cc/nodes/wait_for_item.hpp"
#include "engines/bt_cc/nodes/write_integer.hpp"

using namespace std::chrono_literals;

namespace bt_cc_engine {

// bt.cc の Sequence・Selector は毎 tick 先頭の子から評価し直す（BT.CPP の Reactive に当たる）.
// BT.CPP の Sequence・Fallback に当たるのは StatefulSequence・StatefulSelector
bool Tree::build(const std::string& group, const std::string& label, int size) {
  // ビルダーは _() の数で深さを表す
  auto at = [&](int depth) -> bt::Tree& {
    for (int level = 0; level < depth; level++) root_._();
    return root_;
  };

  if (group == "traverse" && label == "Leaf") {
    root_.Action<Noop>();
  } else if ((group == "traverse" || group == "resume") && label == "Deep") {
    for (int depth = 0; depth < size; depth++) at(depth).StatefulSequence();
    if (group == "traverse")
      at(size).Action<Noop>();
    else
      at(size).Action<Running>();
  } else if (group == "traverse" && label == "Wide") {
    root_.StatefulSequence();
    for (int index = 0; index < size; index++) at(1).Action<Noop>();
  } else if (group == "guard" && (label == "Sequence" || label == "Reactive")) {
    const std::size_t x = world_.index("x");
    if (label == "Sequence")
      root_.StatefulSequence();
    else
      root_.Sequence();
    for (int index = 0; index < size; index++) at(1).Condition<IsPositive>(x);
    at(1).Action<Running>();
  } else if (group == "port" && label == "ReadBlackboard") {
    root_.Action<ReadInteger>(world_.index("k"));
  } else if (group == "port" && label == "Write") {
    root_.Action<WriteInteger>(world_.index("written"));
  } else if (group == "lifecycle" && label == "StartAndSucceed") {
    root_.Action<Counter>(1);
  } else if (group == "lifecycle" && label == "Halt") {
    root_.Sequence()._().Condition<Alternate>()._().Action<Running>();
  } else if (group == "decorator" && label == "TimeoutNoop") {
    root_.Timeout(100000ms)._().Action<Noop>();
  } else if (group == "delivery") {
    const std::size_t battery = world_.index("battery");
    const std::size_t item_visible = world_.index("item_visible");
    const std::size_t holding = world_.index("holding");
    const std::size_t delivered = world_.index("delivered");
    const std::size_t charging = world_.index("charging");

    bt::Tree pick_up("PickUp");
    pick_up.C<RestartAfterInterruption>()
        ._().StatefulSequence()
        ._()._().Action<MoveTo>("conveyor", 40)
        ._()._().C<RestartAfterInterruption>()
        ._()._()._().Timeout(3000ms)
        ._()._()._()._().Action<WaitForItem>(item_visible)
        // Retry(n) は失敗のあと n 回やり直す. BT.CPP の num_attempts="3"（3回まで試す）に合わせる
        ._()._().C<RestartAfterInterruption>()
        ._()._()._().Retry(2, 0ms)
        ._()._()._()._().Action<Grasp>(holding)
        .End();

    bt::Tree recharge("Recharge");
    recharge.StatefulSequence()
        ._().Action<MoveTo>("dock", 30)
        ._().Action<Charge>(battery, 90, charging)
        .End();

    root_.StatefulSelector()
        ._().Sequence()
        ._()._().Not()
        ._()._()._().Condition<IsBatteryLow>(battery, 30)
        ._()._().C<RestartAfterInterruption>()
        ._()._()._().StatefulSequence()
        // 運んでいる途中で充電に割り込まれたら、拾い直さない
        ._()._()._()._().C<RestartAfterInterruption>()
        ._()._()._()._()._().StatefulSelector()
        ._()._()._()._()._()._().Condition<IsPositive>(holding)
        ._()._()._()._()._()._().Subtree(std::move(pick_up))
        ._()._()._()._().Action<MoveTo>("shelf", 40)
        ._()._()._()._().Action<FinishDelivery>(holding, delivered)
        ._().Subtree(std::move(recharge));
  } else if (group == "robot") {
    root_.Selector();
    at(1).Sequence();
    for (int index = 0; index < 10; index++) at(2).Condition<IsPositive>(world_.index("e" + std::to_string(index)));
    at(2).Action<Running>();
    at(1).Sequence();
    for (int index = 0; index < 20; index++) at(2).Condition<IsPositive>(world_.index("c" + std::to_string(index)));
    at(2).C<RestartAfterInterruption>();
    at(3).StatefulSequence();
    for (int index = 0; index < 30; index++) at(4).Action<Counter>(10);
    at(1).Action<Running>();
  } else {
    return false;
  }

  root_.End();
  root_.BindTreeBlob(blob_);
  return true;
}

}  // namespace bt_cc_engine
