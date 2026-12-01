// kodama — a fast behavior tree core for robots
//
//  * The tree is flattened into contiguous arrays (TreeDef). Built-in control
//    nodes are executed by one interpreter: no per-node mutex, clock or signal.
//  * Ports are resolved when a Tree is instantiated. In<T>/Out<T> hold a direct
//    pointer to a typed slot; literals are converted once.
//  * Pure conditions are cached on the versions of their input slots, and
//    reactive guards are skipped while none of their inputs changed.
//  * The running path is recorded; later ticks resume at its top, so a
//    long-running action costs the same at any depth.
//  * Single-threaded tick. Other threads use Tree::post() and Tree::wake().
#pragma once

#include "kodama/core/parse.hpp"
#include "kodama/core/status.hpp"
#include "kodama/blackboard/blackboard.hpp"
#include "kodama/blackboard/port.hpp"
#include "kodama/blackboard/slot.hpp"
#include "kodama/node/binder.hpp"
#include "kodama/node/context.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/node/registry.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/tree/builder.hpp"
#include "kodama/tree/definition.hpp"
#include "kodama/tree/kind.hpp"
#include "kodama/tree.hpp"
