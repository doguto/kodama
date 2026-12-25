#pragma once
#include <cstdint>

#include "kodama/blackboard/slot.hpp"
#include "script/check/type.hpp"

namespace kodama::script {

// スクリプトから使えるスロットの C++ 型はこれだけ
enum class SlotKind : uint8_t { Boolean, Integer32, Integer64, UnsignedInteger32, Double, Float, String, None };

SlotKind slot_kind(const SlotBase& slot);
SlotKind slot_kind(const SlotType& slot_type);
Type type_of(SlotKind kind);

}  // namespace kodama::script
