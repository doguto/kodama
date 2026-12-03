#pragma once
#include <memory>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/tree/definition.hpp"

namespace kodama::script {

// 葉のポートの型を使って型推論するため、登録された葉のスロットが作られた後に呼ぶこと
void bind_scripts(const TreeDefinition& definition, Blackboard& blackboard, std::vector<std::unique_ptr<Leaf>>& leaves);

}  // namespace kodama::script
