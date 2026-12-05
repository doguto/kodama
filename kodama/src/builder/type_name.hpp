#pragma once
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <typeinfo>

#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

#include "kodama/blackboard/slot.hpp"

namespace kodama::builder {

// エラーメッセージ用の、読める型名
inline std::string type_name(const SlotType& type) {
  const std::type_info& info = *type.type;
  if (info == typeid(std::string)) return "string";

#if __has_include(<cxxabi.h>)
  int status = 0;
  std::unique_ptr<char, void (*)(void*)> demangled(abi::__cxa_demangle(info.name(), nullptr, nullptr, &status), std::free);
  if (status == 0 && demangled) return demangled.get();
#endif

  return info.name();
}

}  // namespace kodama::builder
