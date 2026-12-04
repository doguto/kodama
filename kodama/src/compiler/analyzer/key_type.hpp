#pragma once
#include <string>

#include "compiler/ir.hpp"
#include "kodama/blackboard/slot.hpp"
#include "script/ast.hpp"

namespace kodama::analyzer {

script::Type script_type_of(const SlotType& type);

// スクリプトだけが使うキーの C++ の型
const SlotType& canonical_type(script::Type type);

bool compatible(const ir::Signature::Key& left, const ir::Signature::Key& right);

std::string describe(const ir::Signature::Key& key);

}  // namespace kodama::analyzer
