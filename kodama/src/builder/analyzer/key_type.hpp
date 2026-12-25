#pragma once
#include <map>
#include <string>

#include "builder/ir/signature.hpp"
#include "kodama/blackboard/slot.hpp"
#include "script/check/type.hpp"

namespace kodama::builder {

script::Type script_type_of(const SlotType& type);

// スクリプトだけが使うキーの C++ の型
const SlotType& canonical_type(script::Type type);

bool compatible(const ir::Signature::Key& left, const ir::Signature::Key& right);

std::string describe(const ir::Signature::Key& key);

// 同じキーが何度も現れたら、型の決まっていないものやスクリプトの型だけのものを、C++ の型まで決まったもので上書きする
void merge_key(std::map<std::string, ir::Signature::Key, std::less<>>& keys, const std::string& key, const ir::Signature::Key& entry);

}  // namespace kodama::builder
