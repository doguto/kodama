#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

// 独自ロボコン（trees/kodama/scenarios/）の葉. 条件と代入は kodama の式と Script で書くので、ここにはない
namespace kodama_engine::contest {

// ticks tick かけて終わる動作. hold が 0 でない間は進まない
struct Work : Action {
  In<int64_t> ticks{this, "ticks"};
  In<int64_t> hold{this, "hold"};
  int64_t elapsed = 0;

  void on_start() override { elapsed = 0; }

  Status on_tick() override {
    if (*hold != 0) return Status::Running;
    return ++elapsed >= *ticks ? Status::Success : Status::Running;
  }
};

// flag が正になるまで待つ. budget tick 待っても来なければ失敗
struct Wait : Action {
  In<int64_t> flag{this, "flag"};
  In<int64_t> budget{this, "budget"};
  int64_t waited = 0;

  void on_start() override { waited = 0; }

  Status on_tick() override {
    if (*flag > 0) return Status::Success;
    return ++waited >= *budget ? Status::Failure : Status::Running;
  }
};

// ticks tick かけて試し、1回おきに失敗する
struct Try : Action {
  In<int64_t> ticks{this, "ticks"};
  int64_t elapsed = 0;
  int64_t attempts = 0;

  void on_start() override { elapsed = 0; }

  Status on_tick() override {
    if (++elapsed < *ticks) return Status::Running;
    return ++attempts % 2 == 1 ? Status::Failure : Status::Success;
  }
};

// level を 1 tick に 1 ずつ上げ、target に届いたら終わる
struct Charge : Action {
  In<int64_t> target{this, "target"};
  Out<int64_t> level{this, "level"};

  Status on_tick() override {
    int64_t& value = level.reference();
    value += 1;
    level.touch();
    return value >= *target ? Status::Success : Status::Running;
  }
};

// すぐ終わる計算. out = (a * 7 + b) % mod
template <class Base>
struct ComputeOf : Base {
  In<int64_t> a{this, "a"};
  In<int64_t> b{this, "b"};
  In<int64_t> mod{this, "mod"};
  Out<int64_t> out{this, "out"};

  int64_t compute() {
    const int64_t value = (*a * 7 + *b) % *mod;
    out.set(value);
    return value;
  }
};

// 1 tick の中で続けて実行される
struct Compute : ComputeOf<SyncAction> {
  NodeResult tick() override {
    compute();
    return done(Status::Success);
  }
};

// 比較用: 同じ計算を Action にしたもの. 1 tick に1つの Action の枠を使う
struct ComputeAction : ComputeOf<Action> {
  Status on_tick() override {
    compute();
    return Status::Success;
  }
};

}  // namespace kodama_engine::contest
