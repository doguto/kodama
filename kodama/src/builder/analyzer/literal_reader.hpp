#pragma once
#include <string>

#include "kodama/blackboard/blackboard.hpp"

namespace kodama::analyzer {

// リテラルがその型として読めるかを、実際に読んで確かめる
class LiteralReader {
 public:
  bool readable(const SlotType& type, const std::string& text) {
    SlotBase* slot = scratch_.anonymous(type);
    return type.parse(*slot, text);
  }

 private:
  Blackboard scratch_;
};

}  // namespace kodama::analyzer
