#pragma once
#include <memory>

namespace kodama::builder {

// 型を確かめたあとで、所有権ごと Derived として受け取る
template <class Derived, class Base>
std::unique_ptr<Derived> take(std::unique_ptr<Base>& pointer) {
  return std::unique_ptr<Derived>(static_cast<Derived*>(pointer.release()));
}

}  // namespace kodama::builder
