#pragma once
#include <string>

#include "kodama/blackboard/slot.hpp"

namespace kodama::builder {

// エラーメッセージ用の、読める型名
std::string type_name(const SlotType& type);

}  // namespace kodama::builder
