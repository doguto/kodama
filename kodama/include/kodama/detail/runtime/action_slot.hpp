#pragma once

namespace kodama::detail {

// Node に Action の枠を使わせる。Action と Parallel だけが渡す
struct UsesActionSlot {
  explicit UsesActionSlot() = default;
};

}  // namespace kodama::detail
