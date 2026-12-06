#pragma once
#include "kodama/detail/tree/definition.hpp"

namespace kodama::builder {

// 平らにした木から、実行時の配置（最大の深さ、Parallel の閾値）を決めて書き込む
void compute_layout(TreeDefinition& definition);

}  // namespace kodama::builder
