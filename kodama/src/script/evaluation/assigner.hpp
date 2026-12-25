#pragma once

namespace kodama::script {

// 値が変わったときだけスロットの版を上げる
struct Assigner {
  virtual ~Assigner() = default;
  virtual void execute() const = 0;
};

}  // namespace kodama::script
