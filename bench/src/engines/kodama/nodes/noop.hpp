#pragma once
#include <kodama/kodama.hpp>

#include "common/alloc_counter.hpp"

using namespace kodama;

namespace kodama_engine {

// すぐ終わる葉. 同じ tick のうちに次の葉へ進む
struct Noop : SyncAction {
  NodeResult tick() override {
    global_sink = global_sink + 1;
    return done(Status::Success);
  }
};

}  // namespace kodama_engine
