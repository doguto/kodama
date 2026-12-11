# Benchmark

English | [日本語](README_ja.md)

Comparison benchmark between kodama and other BT libraries

Each library runs trees with the same behavior in the same binary, and the time per tick is compared. Leaves do minimal work, so the cost of the library itself is measured. Results: [`results/latest.csv`](results/latest.csv).

| Library | Version | How the tree is built |
| --- | --- | --- |
| kodama | this repository | XML in `trees/kodama/` |
| [BehaviorTree.CPP](https://github.com/BehaviorTree/BehaviorTree.CPP) | 4.11.1 | XML in `trees/btcpp/` |
| [bt.cc](https://github.com/hit9/bt.cc) | v0.4.5 (`2355947`) | code ([`src/engines/bt_cc/`](src/engines/bt_cc/)) |
| [BrainTree](https://github.com/arvidsson/BrainTree) | `ff3bc1f` | code ([`src/engines/brain_tree/`](src/engines/brain_tree/)) |
| [beehive](https://github.com/cbush/beehive) | `b85c156` | code ([`src/engines/beehive/`](src/engines/beehive/)) |
| [py_trees](https://github.com/splintered-reality/py_trees) | 2.6.0 (Python 3.13) | code ([`python/py_trees_benchmark.py`](python/py_trees_benchmark.py)) |

## Environment

OS: Ubuntu 24.04.5 LTS (cloud VM)
CPU: Intel Xeon 2.30GHz (4 vCPUs)
Compiler: GCC 13.3 (Release)

Median of 10 runs pinned to one vCPU (a separate 10 runs for `subtree`). The interquartile range per case is about 10% of the median (4–9% for the delivery robot's p50, 27% for bt.cc only).

## Cases

| Kind | Trees | Measures |
| --- | --- | --- |
| [Operations](#operations) | `trees/*/operations/` | Time per tick of small trees that isolate one operation |
| [Scenarios](#scenarios) | `trees/*/scenarios/` | Distribution of tick times over 200,000 ticks of a robot tree |

Cases a library cannot express are shown as "not available" in the charts (see [Differences between libraries](#differences-between-libraries)).

### Operations

#### Single leaf

`operations/leaf.xml`

One tick of a tree with a single leaf (`Noop`): the minimum cost of a tick.

![leaf](results/charts/leaf.svg)

#### Wide

`operations/wide.xml`

| id | Content |
| --- | --- |
| `Sequence<N>` | N Noops under a Sequence (depth 1) |

Time until the Sequence finishes (one full pass). kodama advances only one Action per tick, so a pass takes N ticks; the other libraries take 1 tick.

At N=1024, a pass takes 7.0 μs in kodama (about 6.8 ns per tick). BrainTree (2.2 μs) and beehive (3.8 μs), which run all N in one tick, are faster. BT.CPP takes 155 μs.

![wide sequence](results/charts/wide_sequence.svg)

#### Depth

`operations/depth.xml`

| id | Content | kodama | Other libraries |
| --- | --- | --- | --- |
| `Sequence<N>` | N nested Sequences; the leaf at the tip keeps returning Running | `Sequence` | Sequence (resumes from the Running child) |
| `Check<N>` | N levels, each checking a condition every tick; the leaf at the tip keeps returning Running | `While` at each level | A reactive Sequence at each level (first child is the condition) |

Time per tick. To measure the execution model (strands) rather than the optimizer, kodama runs with optimization off (with it on, single-child Sequences are folded and `Sequence<N>` becomes a single leaf). BT.CPP reads at most 256 levels of XML nesting, so depth goes up to 200.

- `Sequence<N>`: kodama resumes from the tip of the running path, so it stays at 4–5 ns regardless of depth. The other libraries walk down from the root to the Running child every tick, so the cost grows with depth (at depth 200: BrainTree 762 ns, BT.CPP 19.9 μs)
- `Check<N>`: every level's condition is evaluated every tick, so kodama also grows with depth (about 4.3 ns per level, 859 ns at depth 200). At depth 200: BrainTree 3.1 μs, bt.cc 8.1 μs, BT.CPP 63 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | Content |
| --- | --- |
| `Sequence<N>` | N Scripts (`x += 1`) under a Sequence |

Time per tick (the Sequence finishes in one tick in every library). To show the effect of build-time optimization, kodama is measured with optimization on and off. With it on, adjacent Scripts are merged into one ([`docs/optimization.md`](../docs/optimization.md)). BT.CPP uses its `Script` node. bt.cc, BrainTree, beehive and py_trees have no scripting, so the same work is a C++ / Python leaf (`Increment`), which favors them since nothing is interpreted.

At N=256, kodama takes 695 ns with optimization and 1.9 μs without (2.7x). It is faster than beehive's C++ leaves (886 ns). BT.CPP allocates once per Script and takes 101 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | Content |
| --- | --- |
| `Nest<N>` | SubTrees nested N levels, passing key `x` as an argument at each level. The leaf at the tip (`Observe`) reads `x` and keeps returning Running |

Time per tick. kodama is measured with optimization on and off. kodama expands SubTrees at build time and resolves keys to slots (regardless of optimization). BT.CPP keeps a node and a blackboard per SubTree and connects arguments to the parent blackboard by remapping. Trees in bt.cc (`Subtree`) and beehive (`tree()`) take no arguments, so `x` is passed directly in code. BrainTree and py_trees have no SubTree mechanism and are excluded.

kodama stays at 7–8 ns regardless of depth, with or without optimization. The other libraries grow with depth: at depth 200, beehive 564 ns, bt.cc 3.8 μs and BT.CPP 46.9 μs (about 230 ns per level, as reading a remapped key walks up the parent blackboards).

![subtree nest](results/charts/subtree_nest.svg)

### Scenarios

#### Delivery robot

`scenarios/delivery.xml`

Same structure as [`example/trees/delivery.xml`](../example/trees/delivery.xml). Picks up items from a conveyor and carries them to a shelf, interrupting the work to charge when the battery runs low. Uses SubTree (argument remapping), `Timeout`, `Retry`, `Script` and output ports; the only condition checked every tick is the battery. kodama's `While` is written as `ReactiveSequence` + `Inverter` in BT.CPP, and `If` as `_skipIf`.

- `MoveTo` finishes in `ticks` ticks (40 ticks to the conveyor and shelf, 30 ticks to the charger)
- Sensors update every 10 ticks. The battery drops by 1 (rises by 3 while charging). An item arrives on the conveyor every 120 ticks and disappears when grasped
- `Grasp` fails every other attempt and is retried by `Retry`
- Below 30 battery, the work is interrupted and the robot charges to 90. If interrupted while holding an item, it delivers it without picking up again

![delivery](results/charts/delivery.svg)

Over 200,000 ticks, BT.CPP, bt.cc, BrainTree and py_trees deliver 1191 items and kodama 1363. kodama advances only one Action per tick, so each switch between Actions lags the others by one tick, which shifts the charging cycle relative to item arrival. Time per delivery (mean tick time × 200,000 ÷ deliveries) is 237 μs for BT.CPP and 5.9 μs for kodama, 41x, close to the per-tick comparison (35x on the mean).

#### Reactive tree with 30 conditions

`scenarios/robot.xml`

A stress test with many condition nodes evaluated every tick. BT.CPP uses 66 nodes (30 reactive conditions, a 30-step task, waiting); kodama uses 38 nodes with the same behavior written with `While` and conditions inside expressions. Percentiles of tick time over 200,000 ticks. Most of the cost per tick is evaluating 20 conditions.

- Each step of the task finishes in 10 ticks; after 30 steps it starts over
- Sensor values (`c*`) change every 10 ticks
- Every 1000 ticks an emergency stop (`e*`) is raised for 50 ticks, interrupting the task. After release, the task starts over

![robot](results/charts/robot.svg)

#### Five custom robot contests

Trees written by `contests/generate.py` (`trees/kodama/contests/`, `trees/btcpp/contests/`) and their specs (`trees/spec/contests/`)

Five made-up robot-contest rule sets, each with one tree built for it, from small to very large, to compare speed on trees shaped like real robot trees. No results table or chart is included; measure with `bench_compare shooter relay treasure factory team` (passing group names measures only those groups).

| Rule | Nodes | Description |
| --- | ---: | --- |
| ① Ball shooter `shooter` | 11 | Wait for a load, pick a lit target, aim and shoot. Stop while paused |
| ② Line-trace relay `relay` | 52 | Visit 12 stops in order; at each, compute the next stop, move, read the baton and record. Stop while an obstacle is present; do not run after the time limit |
| ③ Treasure hunt `treasure` | 121 | Search 16 cells in order (up to 3 retries on failure), dig at the treasure cell and bring it back. Interrupt and recharge when the battery drops below 30 |
| ④ Factory line `factory` | 291 | Five lines, each running a conveyor, colour sorting (4 colours; full bins are swapped) and inspection in parallel |
| ⑤ Team match `team` | 906 | Autonomous phase, collection phase (64 zones, each a SubTree) and end-game parking. Watches a pause and 30 faults every tick and recharges when the battery is low |

- Building blocks: `Sequence`, `Fallback`, `ParallelAll`, conditions checked every tick (`While` in kodama, `ReactiveSequence` in BT.CPP), conditions checked on entry (`If`), `Retry`, `Script`, SubTree, and the leaves `Work`, `WaitFor`, `Try`, `ChargeTo` and `Compute`
- Changes in the environment (obstacles, battery drain, lit targets, ...) are the spec's `event` lines, applied the same way to every library at the sensor update every 10 ticks
- Libraries that cannot read XML (bt.cc, BrainTree, beehive, py_trees) build the tree in code from the spec (`src/common/contest.hpp`, `python/py_trees_benchmark.py`)
- The score after 200k ticks is printed to stderr to check that the libraries behaved alike. Scores differ because of these behaviours:
  - kodama advances only one Action per tick, so each Action switch costs one tick more than elsewhere and it scores less. Keep in mind that the amount of work done differs when comparing time per tick
  - `Retry` in bt.cc and py_trees retries on the next tick (BT.CPP and BrainTree retry in the same tick)
  - bt.cc and BrainTree have no halt and detect interruption as "not ticked on the previous tick", which shifts ④ by a few points
  - py_trees' `Parallel` fails as soon as one child fails (BT.CPP's `ParallelAll` waits for all children)
- beehive cannot resume nested composites, so only ① and ②, where every leaf that can be Running is a direct child of the outermost Sequence
- `kodama_all_action` is kodama with `Compute` registered as an `Action` instead of a `SyncAction`, to show how making one-tick leaves `SyncAction` changes the weight of a tick (p99, max) and the score

## Differences between libraries

- bt.cc's `Sequence` and `Selector` re-evaluate from the first child every tick (BT.CPP's Reactive variants). BT.CPP's `Sequence` and `Fallback` correspond to `StatefulSequence` and `StatefulSelector`
- BrainTree has no reactive composites, `Timeout` or `Retry`, so they are written here like the leaves (`src/engines/brain_tree/nodes/`)
- bt.cc, BrainTree and beehive have no halt, so interrupted nodes keep their intermediate state. Our leaves and the stateful library nodes (wrapped in `RestartAfterInterruption`) start over when they were not ticked on the previous tick
- beehive keeps the resume position only for the outermost composite, so nested Sequences cannot resume midway. The delivery robot cannot be written and is excluded. Conditions checked every tick are split into a separate tree, as beehive's README suggests, and run before the task tree every tick (`Check<N>` keeps no resume position and is evaluated from the root every tick). Composites are `std::function`s and allocate once per composite per tick
- py_trees is Python. Measured the same way as the C++ side

## Tree definitions

Trees with the same id in `trees/kodama/` and `trees/btcpp/` behave the same. Since kodama calls conditions inside `If`/`While` expressions, trees with conditions (`Check<N>` in `depth`, `robot`) differ in structure. BT.CPP's XML has no variable declarations, so initial values are read from kodama's `<Variable>` and set on BT.CPP's blackboard. The other libraries build trees with the same behavior in code.

In the CSV, `group` is the file name, `label` is the tree id without its size, and `n` is the size (0 for cases without one). Charts go to `charts/<group>_<label>.svg` for sized cases and `charts/<group>.svg` otherwise.

Leaf nodes are provided under the same names for each library (one node per file, `src/engines/*/nodes/`). In kodama, conditions (`IsPositive`, `IsBatteryLow`) are registered as `Condition`.

| Node | Behavior |
| --- | --- |
| `Noop` | Always Success |
| `Running` | Always Running |
| `Counter` | Success on the `limit`-th tick after entry, Running until then |
| `IsPositive` | Success if input `x` > 0 (true in kodama) |
| `IsBatteryLow` | Success if input `battery` < `threshold` (true in kodama) |
| `MoveTo` | Reads `goal` on entry; Success on the `ticks`-th tick, Running until then |
| `WaitForItem` | Success if input `visible` > 0, Running until then |
| `Grasp` | Failure every other time. On success, writes 1 to output `holding` |
| `Observe` | Reads input `value` every tick and keeps returning Running |
| `Increment` | Adds 1 to `x` and succeeds (the Script `x += 1` of kodama and BT.CPP; only in libraries without scripting) |
| `Charge` | Running until input `battery` reaches `target`, writing 1 to output `charging`. 0 on finish and on halt |

## Measuring and regenerating charts

Requires `behaviortree_cpp`. CMake fetches bt.cc, BrainTree and beehive at pinned commits. `results/latest.csv` is the per-case median of 10 alternating runs each of `bench_compare` and `py_trees_benchmark.py` under the following conditions.

- Pin to one vCPU with `taskset -c 2`
- No other heavy workloads

```bash
cmake -S bench -B build-bench && cmake --build build-bench
taskset -c 2 ./build-bench/bench_compare > compare.csv
pip install py_trees==2.6.0
taskset -c 2 python3 bench/python/py_trees_benchmark.py > py_trees.csv
python3 bench/plot.py bench/results compare.csv py_trees.csv   # latest.csv, charts/ and tick_latency.svg (for the top README). Pass CSVs from several runs to take the median
```

`results/2026-12-02_engine_comparison.csv` records the comparison used to choose kodama's execution model (recursive / SuperNode / strand / hybrid). See "Execution model comparison" in [`docs/design.md`](../docs/design.md).
