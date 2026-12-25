#pragma once
#include <string>

#include "builder/ir/tree.hpp"

namespace kodama::builder::ir {

// 人が読むための、インデントした木の文字列。形式は固定しない（テストで全文を比べない）
std::string dump(const Tree& tree);

}  // namespace kodama::builder::ir
