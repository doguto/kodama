#pragma once
#include <cstddef>
#include <functional>
#include <new>
#include <utility>

#include "kodama/component/component.hpp"

namespace kodama {

// 登録した型を、builder が用意した場所に作る。場所は Tree がノードをまとめて置く領域
struct ComponentFactory {
  size_t size;
  size_t alignment;
  std::function<Component*(void* memory)> construct;

  template <typename T, typename... Arguments>
  static ComponentFactory of(Arguments&&... arguments) {
    return {sizeof(T), alignof(T), [... captured = std::forward<Arguments>(arguments)](void* memory) -> Component* {
              return new (memory) T(captured...);
            }};
  }
};

}  // namespace kodama
