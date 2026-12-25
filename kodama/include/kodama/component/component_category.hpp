#pragma once
#include <cstdint>

namespace kodama {

// 登録した種別がどこに書けるか
enum class ComponentCategory : uint8_t { Action, SyncAction, Decorator, Control, Condition };

}  // namespace kodama
