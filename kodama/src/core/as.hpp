#pragma once
#include <type_traits>
#include <typeinfo>

namespace kodama {

// object が T なら指す。T は final なので、型の比較だけで分かる
template <class T, class Base>
auto as(Base& object) {
  static_assert(std::is_final_v<T>);

  using Target = std::conditional_t<std::is_const_v<Base>, const T, T>;
  return typeid(object) == typeid(T) ? static_cast<Target*>(&object) : nullptr;
}

}  // namespace kodama
