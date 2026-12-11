#pragma once

namespace kodama::detail {

// Node に Action の枠を使わせる。Action と Parallel だけが渡す
struct UsesActionSlot {
  explicit UsesActionSlot() = default;
};

// Action の枠を使わない Action にする。黒板のほかに作用せずすぐ終わる Script と定数だけが渡す。
// ユーザーの Action が枠を使わずにすむと、Action は 1 tick に1回という約束が破れる.
// ユーザーのすぐ終わる葉は、Action ではなく SyncAction で書く（Running にならないので枠を使わない）
struct InstantAction {
  explicit InstantAction() = default;
};

}  // namespace kodama::detail
