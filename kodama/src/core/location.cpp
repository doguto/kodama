#include "kodama/core/location.hpp"

namespace kodama {

std::string to_string(const Location& location) {
  std::string out = location.file ? *location.file + ":" : "";
  return out + std::to_string(location.line) + ":" + std::to_string(location.column);
}

}  // namespace kodama
