#pragma once
#include "kodama/tree/definition.hpp"

namespace kodama {

// TreeDef の解析用フィールド（深さ、Parallel の閾値、strand の配置）を埋める。
// TreeBuilder::build() から呼ばれる。
void analyze(TreeDef& def);

}  // namespace kodama
