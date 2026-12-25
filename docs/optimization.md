# Optimization

English | [日本語](optimization_ja.md)

At build time, the intermediate representation (`ir::Tree`) is rewritten without changing behavior. The main targets are the nesting and redundant nodes produced by SubTree expansion. In BehaviorTree.CPP, the XML structure is the runtime structure as is.

- Enabled by default. Disable with `TreeBuilder::set_optimization(false)`
- One Optimizer per kind of optimization (`src/builder/optimizer/`). Each header describes what it does and why behavior is preserved
- The entry `Optimizer` walks the tree from leaves to root and applies the optimizers to each node until none of them rewrites it

## What "behavior is preserved" means

Identical before and after optimization:

- The order of calls on Actions, custom decorators and custom control nodes
- The sequence of Success / Failure returned by the root
- Writes to the blackboard. Keys and slot types are unchanged too

May change:

- The number of nodes and their indices (`Tree::size()`, `Tree::running_path()`)
- Unreachable leaves are not created
- The number of ticks until completion (only decreases), because a `Parallel` with one child is removed and no longer counts as an Action
- The number of Condition calls, because expressions are folded assuming no side effects (`IsBatteryLow(...) && false` → `false`)

## Main rewrites

| Kind | Example |
| --- | --- |
| Constant folding | `x && false` → `false`, `AlwaysSuccess` → constant |
| Removing branches decided by literal conditions | `If(enabled, x)` with `enabled="true"` passed to the SubTree → `x` |
| Removing redundant decorators | `Inverter(Inverter(x))` → `x`, `Repeat(1)` / `Delay(0)` → child |
| Flattening nesting | `Sequence(a, Sequence(b, c))` → `Sequence(a, b, c)` (same kind only) |
| Removing constant children | Drop children after a stopping constant |
| Removing single-child control nodes | `Sequence(x)` → `x` |
| Grouping nodes that finish at once | `Sequence(a, b, Move)` → `Sequence(SyncSequence(a, b), Move)`. Two or more `SyncAction` / `Script` / constants in a row become one leaf that ticks them in turn without pushing them onto the strand (`Sequence` / `Fallback` only) |
| Slot layout | Place new keys in one region, ordered by alignment |

## Performance

Cloud VM (Intel Xeon 2.3GHz, 4 vCPUs), GCC 13.3, Release. Mean time per tick.

| Case | Off | On |
| --- | ---: | ---: |
| 16 nested single-child `Sequence`s | 161 ns | 7.2 ns |
| `Inverter(Inverter(leaf))` × 8 | 21 ns | 10.7 ns |
| `Repeat(1)` + `Delay(0)` × 8 | 47 ns | 10.7 ns |
| Resuming a Running leaf (under 16 nested `Sequence`s) | 5.5 ns | 5.3 ns |

The gains apply when a node is first entered and when returning upward after a child finishes. Resuming from Running starts at the tip of the strand, so it is independent of depth with or without optimization.

## Tests

- `test/builder/test_optimizer.cpp`: Checks the shape of the optimized tree for each kind of rewrite
- `test/fuzz/test_reference_fuzz.cpp`: Runs random trees on a reference implementation and on kodama with optimization off and on, and checks that the event logs match
