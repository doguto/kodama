#pragma once
#include <kodama/kodama.hpp>

#include "common/alloc_counter.hpp"

using namespace kodama;

namespace kodama_engine {

// BT.CPP の SyncActionNode に当たる. すぐ終わるので、1 tick の中で続けて実行される
struct Noop : SyncAction {
  NodeResult tick() override {
    global_sink = global_sink + 1;
    return done(Status::Success);
  }
};

}  // namespace kodama_engine
