#pragma once
#include "builder/ir/action.hpp"
#include "builder/ir/constant.hpp"
#include "builder/ir/control.hpp"
#include "builder/ir/custom_control.hpp"
#include "builder/ir/custom_decorator.hpp"
#include "builder/ir/decorator.hpp"
#include "builder/ir/delay.hpp"
#include "builder/ir/if.hpp"
#include "builder/ir/if_else.hpp"
#include "builder/ir/parallel.hpp"
#include "builder/ir/parallel_all.hpp"
#include "builder/ir/repeat.hpp"
#include "builder/ir/retry.hpp"
#include "builder/ir/script.hpp"
#include "builder/ir/switch.hpp"
#include "builder/ir/timeout.hpp"
#include "builder/ir/while.hpp"

namespace kodama::builder::ir {

// ノードの種類ごとの処理。種類を足すと、対応していない Visitor はコンパイルできなくなる
class Visitor {
 public:
  virtual ~Visitor() = default;

  virtual void visit(const Action& node) = 0;
  virtual void visit(const Script& node) = 0;
  virtual void visit(const Constant& node) = 0;
  virtual void visit(const Decorator& node) = 0;
  virtual void visit(const Repeat& node) = 0;
  virtual void visit(const Retry& node) = 0;
  virtual void visit(const Timeout& node) = 0;
  virtual void visit(const Delay& node) = 0;
  virtual void visit(const If& node) = 0;
  virtual void visit(const While& node) = 0;
  virtual void visit(const CustomDecorator& node) = 0;
  virtual void visit(const Control& node) = 0;
  virtual void visit(const Parallel& node) = 0;
  virtual void visit(const ParallelAll& node) = 0;
  virtual void visit(const IfElse& node) = 0;
  virtual void visit(const Switch& node) = 0;
  virtual void visit(const CustomControl& node) = 0;
};

}  // namespace kodama::builder::ir
