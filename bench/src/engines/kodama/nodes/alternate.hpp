#pragma once
#include <kodama/kodama.hpp>

using namespace kodama;

namespace kodama_engine {

// 評価のたびに真と偽を交互に返す
struct Alternate : Condition {
  bool holds = false;

  bool evaluate(Context&) override {
    holds = !holds;
    return holds;
  }
};

}  // namespace kodama_engine
