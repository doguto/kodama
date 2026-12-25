#pragma once
#include <string>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/core/location.hpp"

namespace kodama::builder {

// リテラルがその型として読めるかを、実際に読んで確かめる
class LiteralChecker {
 public:
  bool readable(const SlotType& type, const std::string& text);

  // 読めなければ fail する。description は "port 'x' of <Name>" の形、type_text はエラーに出す型名
  void check(
    const Location& location,
    const std::string& description,
    const SlotType& type,
    const std::string& type_text,
    const std::string& text
  );

 private:
  Blackboard scratch_;
};

}  // namespace kodama::builder
