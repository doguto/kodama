#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

// Retry を通るように、1回おきに失敗する. BT.CPP の SyncActionNode に当たる
struct Grasp : SyncAction {
  Out<int64_t> holding{this, "holding"};
  int64_t attempts = 0;

  NodeResult tick() override {
    if (++attempts % 2 == 1) return done(Status::Failure);
    holding.set(1);
    return done(Status::Success);
  }
};

}  // namespace kodama_engine
