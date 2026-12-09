#pragma once
#include <bt.h>

#include <any>

#include "common/world.hpp"

namespace bt_cc_engine {

// README の勧めどおり、変数はブラックボードではなく Context の data に入れた struct で受け渡す
inline World& world_of(const bt::Context& context) { return *std::any_cast<World*>(context.data); }

}  // namespace bt_cc_engine
