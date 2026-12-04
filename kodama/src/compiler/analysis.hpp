#pragma once
#include "kodama/detail/tree/definition.hpp"

namespace kodama {

// TreeDefinition の解析用フィールド（深さ、Parallel の閾値、strand の配置）を埋める。
// TreeBuilder::build() から呼ばれる。
void analyze(TreeDefinition& definition);

}  // namespace kodama
