// kodama: a fast behavior tree core for robots.
//  * Trees are built from XML ahead of time (parse, analyze, optimize, generate).
//  * Leaves: Action (runs over ticks, one per tick), SyncAction (finishes at once), Condition (called in If / While).
//  * A tick resumes from the tip of the running path, so its cost does not depend on depth.
#pragma once

#include "kodama/core/parse.hpp"
#include "kodama/core/status.hpp"
#include "kodama/blackboard/blackboard.hpp"
#include "kodama/blackboard/slot.hpp"
#include "kodama/component/condition.hpp"
#include "kodama/component/context.hpp"
#include "kodama/component/port.hpp"
#include "kodama/runtime/action.hpp"
#include "kodama/runtime/control.hpp"
#include "kodama/runtime/decorator.hpp"
#include "kodama/runtime/sync_action.hpp"
#include "kodama/tree.hpp"
#include "kodama/tree_builder.hpp"
