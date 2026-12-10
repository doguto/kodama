#include "engines/bt_cc/tree.hpp"

#include <chrono>
#include <string>

#include "engines/bt_cc/nodes/charge.hpp"
#include "engines/bt_cc/nodes/counter.hpp"
#include "engines/bt_cc/nodes/finish_delivery.hpp"
#include "engines/bt_cc/nodes/grasp.hpp"
#include "engines/bt_cc/nodes/increment.hpp"
#include "engines/bt_cc/nodes/is_battery_low.hpp"
#include "engines/bt_cc/nodes/is_positive.hpp"
#include "engines/bt_cc/nodes/move_to.hpp"
#include "engines/bt_cc/nodes/noop.hpp"
#include "engines/bt_cc/nodes/observe.hpp"
#include "engines/bt_cc/nodes/restart_after_interruption.hpp"
#include "engines/bt_cc/nodes/running.hpp"
#include "engines/bt_cc/nodes/wait_for_item.hpp"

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

  if (group == "leaf") {
    root_.Action<Noop>();
  } else if (group == "wide") {
    root_.StatefulSequence();
    for (int index = 0; index < size; index++) at(1).Action<Noop>();
  } else if (group == "depth" && label == "Sequence") {
    for (int depth = 0; depth < size; depth++) at(depth).StatefulSequence();
    at(size).Action<Running>();
  } else if (group == "depth" && label == "Check") {
    // 毎 tick 先頭から評価し直す Sequence を入れ子にし、各段の最初の子を条件にする
    const std::size_t x = world_.index("x");
    for (int depth = 0; depth < size; depth++) {
      at(depth).Sequence();
      at(depth + 1).Condition<IsPositive>(x);
    }
    at(size).Action<Running>();
  } else if (group == "script") {
    const std::size_t x = world_.index("x");
    root_.StatefulSequence();
    for (int index = 0; index < size; index++) at(1).Action<Increment>(x);
  } else if (group == "subtree") {
    // Subtree を N 段入れ子にし、先端の葉が x を読む. bt.cc の Subtree は引数を取らないので、x は World の添字で渡す
    bt::Tree level("Level0");
    level.Action<Observe>(world_.index("x")).End();
    for (int depth = 1; depth < size; depth++) {
      bt::Tree outer("Level" + std::to_string(depth));
      outer.Subtree(std::move(level)).End();
      level = std::move(outer);
    }
    root_.Subtree(std::move(level));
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
