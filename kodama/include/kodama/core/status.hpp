#pragma once
#include <chrono>
#include <cstdint>
#include <stdexcept>

namespace kodama {

// Result of a tick.
enum class Status : uint8_t { Idle, Running, Success, Failure };
using Clock = std::chrono::steady_clock;

struct Error : std::runtime_error {
  using std::runtime_error::runtime_error;
};

}  // namespace kodama
