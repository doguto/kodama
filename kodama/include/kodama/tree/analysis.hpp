#pragma once
#include "kodama/tree/definition.hpp"

namespace kodama {

// Build-time analysis of the structure: fills the analysis fields of TreeDef
// (depth, Parallel thresholds, strand layout). Called by TreeBuilder::build().
void analyze(TreeDef& def);

}  // namespace kodama
