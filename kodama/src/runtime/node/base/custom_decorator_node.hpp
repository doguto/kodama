#pragma once
#include <cstdint>
#include <memory>

#include "kodama/detail/runtime/node.hpp"
#include "kodama/detail/runtime/strand.hpp"
#include "kodama/node/decorator.hpp"

namespace kodama::runtime {

// 子は自分の strand で、デコレータが Child::tick() を呼んだときに進む
class CustomDecoratorNode final : public Node {
 public:
  CustomDecoratorNode(Tree& tree, uint32_t child, std::unique_ptr<Decorator> decorator);

  NodeResult tick(Context& context) override;
  void halt() override;

 private:
  Strand strand_;
  uint32_t child_;
  std::unique_ptr<Decorator> decorator_;
  bool running_ = false;
};

}  // namespace kodama::runtime
