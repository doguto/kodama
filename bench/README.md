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

Median of 10 runs pinned to one vCPU. The interquartile range per case is mostly within 10% of the median (7% in the median case). Cases around 5 ns (such as kodama's `subtree`) reach 40–50% from 1–2 ns of jitter. The delivery robot's p50 is 2–3% (24% for bt.cc only).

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

Time until the Sequence finishes (one full pass). `Noop` is a leaf that finishes at once (`SyncAction` in kodama, `SyncActionNode` in BT.CPP), so a pass takes 1 tick in every library.

At N=1024, a pass takes 3.8 μs in kodama (about 3.7 ns per leaf), about the same as beehive (3.8 μs). BrainTree takes 2.2 μs and BT.CPP 155 μs.

![wide sequence](results/charts/wide_sequence.svg)

#### Depth

`operations/depth.xml`

| id | Content | kodama | Other libraries |
| --- | --- | --- | --- |
| `Sequence<N>` | N nested Sequences; the leaf at the tip keeps returning Running | `Sequence` | Sequence (resumes from the Running child) |
| `Check<N>` | N levels, each checking a condition every tick; the leaf at the tip keeps returning Running | `While` at each level | A reactive Sequence at each level (first child is the condition) |

Time per tick. To measure the execution model (strands) rather than the optimizer, kodama runs with optimization off (with it on, single-child Sequences are folded and `Sequence<N>` becomes a single leaf). BT.CPP reads at most 256 levels of XML nesting, so depth goes up to 200.

- `Sequence<N>`: kodama resumes from the tip of the running path, so it stays at about 5 ns regardless of depth. The other libraries walk down from the root to the Running child every tick, so the cost grows with depth (at depth 200: BrainTree 802 ns, BT.CPP 20.8 μs)
- `Check<N>`: every level's condition is evaluated every tick, so kodama also grows with depth (about 4.0 ns per level, 798 ns at depth 200). At depth 200: BrainTree 3.2 μs, bt.cc 8.3 μs, BT.CPP 63 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | Content |
| --- | --- |
| `Sequence<N>` | N Scripts (`x += 1`) under a Sequence |

Time per tick (the Sequence finishes in one tick in every library). To show the effect of build-time optimization, kodama is measured with optimization on and off. With it on, adjacent Scripts are merged into one ([`docs/optimization.md`](../docs/optimization.md)). BT.CPP uses its `Script` node. bt.cc, BrainTree, beehive and py_trees have no scripting, so the same work is a C++ / Python leaf (`Increment`), which favors them since nothing is interpreted.

At N=256, kodama takes 558 ns with optimization and 1.6 μs without (2.9x). It is faster than beehive's C++ leaves (859 ns). BT.CPP allocates once per Script and takes 109 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | Content |
| --- | --- |
| `Nest<N>` | SubTrees nested N levels, passing key `x` as an argument at each level. The leaf at the tip (`Observe`) reads `x` and keeps returning Running |

Time per tick. kodama is measured with optimization on and off. kodama expands SubTrees at build time and resolves keys to slots (regardless of optimization). BT.CPP keeps a node and a blackboard per SubTree and connects arguments to the parent blackboard by remapping. Trees in bt.cc (`Subtree`) and beehive (`tree()`) take no arguments, so `x` is passed directly in code. BrainTree and py_trees have no SubTree mechanism and are excluded.

kodama stays at about 5 ns regardless of depth, with or without optimization. The other libraries grow with depth: at depth 200, beehive 219 ns, bt.cc 1.6 μs and BT.CPP 26.1 μs (about 130 ns per level, as reading a remapped key walks up the parent blackboards).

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

Over 200,000 ticks, BT.CPP, bt.cc, BrainTree and py_trees deliver 1191 items and kodama 1363. kodama advances only one Action that runs over ticks (`MoveTo`, `WaitForItem`, `Charge`) per tick, so each switch between them lags the others by one tick, which shifts the charging cycle relative to item arrival. Time per delivery (mean tick time × 200,000 ÷ deliveries) is 239 μs for BT.CPP and 5.9 μs for kodama, 40x, close to the per-tick comparison (35x on the mean).

#### Reactive tree with 30 conditions

`scenarios/robot.xml`

A stress test with many condition nodes evaluated every tick. BT.CPP uses 66 nodes (30 reactive conditions, a 30-step task, waiting); kodama uses 38 nodes with the same behavior written with `While` and conditions inside expressions. Percentiles of tick time over 200,000 ticks. Most of the cost per tick is evaluating 20 conditions.

- Each step of the task finishes in 10 ticks; after 30 steps it starts over
- Sensor values (`c*`) change every 10 ticks
- Every 1000 ticks an emergency stop (`e*`) is raised for 50 ticks, interrupting the task. After release, the task starts over

![robot](results/charts/robot.svg)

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
| `Noop` | Always Success (`SyncAction` in kodama, `SyncActionNode` in BT.CPP) |
| `Running` | Always Running |
| `Counter` | Success on the `limit`-th tick after entry, Running until then |
| `IsPositive` | Success if input `x` > 0 (true in kodama) |
| `IsBatteryLow` | Success if input `battery` < `threshold` (true in kodama) |
| `MoveTo` | Reads `goal` on entry; Success on the `ticks`-th tick, Running until then |
| `WaitForItem` | Success if input `visible` > 0, Running until then |
| `Grasp` | Failure every other time. On success, writes 1 to output `holding` (`SyncAction` in kodama, `SyncActionNode` in BT.CPP) |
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
