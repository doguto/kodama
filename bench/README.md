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

Median of 10 runs pinned to one vCPU. The interquartile range per case is about 8% of the median (excluding p99.9 and max; 0–7% for the delivery robot's p50, 14% for bt.cc only). max swings widely with VM interrupts.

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

At N=1024, a pass takes 7.4 μs in kodama (about 7.2 ns per tick). BrainTree (2.2 μs) and beehive (4.1 μs), which run all N in one tick, are faster. BT.CPP takes 163 μs.

![wide sequence](results/charts/wide_sequence.svg)

#### Depth

`operations/depth.xml`

| id | Content | kodama | Other libraries |
| --- | --- | --- | --- |
| `Sequence<N>` | N nested Sequences; the leaf at the tip keeps returning Running | `Sequence` | Sequence (resumes from the Running child) |
| `Check<N>` | N levels, each checking a condition every tick; the leaf at the tip keeps returning Running | `While` at each level | A reactive Sequence at each level (first child is the condition) |

Time per tick. To measure the execution model (strands) rather than the optimizer, kodama runs with optimization off (with it on, single-child Sequences are folded and `Sequence<N>` becomes a single leaf). BT.CPP reads at most 256 levels of XML nesting, so depth goes up to 200.

- `Sequence<N>`: kodama resumes from the tip of the running path, so it stays at about 5 ns regardless of depth. The other libraries walk down from the root to the Running child every tick, so the cost grows with depth (at depth 200: BrainTree 796 ns, BT.CPP 20.1 μs)
- `Check<N>`: every level's condition is evaluated every tick, so kodama also grows with depth (about 3.7 ns per level, 752 ns at depth 200). At depth 200: BrainTree 3.3 μs, bt.cc 8.3 μs, BT.CPP 63 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | Content |
| --- | --- |
| `Sequence<N>` | N Scripts (`x += 1`) under a Sequence |

Time per tick (the Sequence finishes in one tick in every library). To show the effect of build-time optimization, kodama is measured with optimization on and off. With it on, adjacent Scripts are merged into one ([`docs/optimization.md`](../docs/optimization.md)). BT.CPP uses its `Script` node. bt.cc, BrainTree, beehive and py_trees have no scripting, so the same work is a C++ / Python leaf (`Increment`), which favors them since nothing is interpreted.

At N=256, kodama takes 564 ns with optimization and 1.6 μs without (2.9x). It is faster than beehive's C++ leaves (913 ns). BT.CPP allocates once per Script and takes 102 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | Content |
| --- | --- |
| `Nest<N>` | SubTrees nested N levels, passing key `x` as an argument at each level. The leaf at the tip (`Observe`) reads `x` and keeps returning Running |

Time per tick. kodama is measured with optimization on and off. kodama expands SubTrees at build time and resolves keys to slots (regardless of optimization). BT.CPP keeps a node and a blackboard per SubTree and connects arguments to the parent blackboard by remapping. Trees in bt.cc (`Subtree`) and beehive (`tree()`) take no arguments, so `x` is passed directly in code. BrainTree and py_trees have no SubTree mechanism and are excluded.

kodama stays at 5–6 ns regardless of depth, with or without optimization. The other libraries grow with depth: at depth 200, beehive 223 ns, bt.cc 1.7 μs and BT.CPP 26.9 μs (about 130 ns per level, as reading a remapped key walks up the parent blackboards).

![subtree nest](results/charts/subtree_nest.svg)

### Scenarios

Six robot-style trees are run for 200,000 ticks to measure the distribution of tick times (mean, p50, p99, p99.9, max). Sensors update every 10 ticks, before the tick, with the same changes for every library. The outcome after 200,000 ticks (deliveries or score) is printed to stderr to check that the libraries behaved alike.

| Scenario | Tree | Nodes | Description |
| --- | --- | ---: | --- |
| [Delivery robot](#delivery-robot) | `scenarios/delivery.xml` | 16 | Picks up items from a conveyor and carries them to a shelf. Charges when the battery runs low |
| [Ball shooter](#ball-shooter) | `scenarios/shooter.xml` | 11 | Waits for a load, aims at the lit target and shoots |
| [Line-trace relay](#line-trace-relay) | `scenarios/relay.xml` | 52 | Visits 12 stops in order, reading and recording a baton at each |
| [Treasure hunt](#treasure-hunt) | `scenarios/treasure.xml` | 121 | Searches 16 cells in order, digs the treasure and brings it back. Charges when the battery runs low |
| [Factory line](#factory-line) | `scenarios/factory.xml` | 291 | Runs a conveyor, sorting and inspection in parallel on 5 lines |
| [Team match](#team-match) | `scenarios/team.xml` | 906 | Autonomous, collection (64 zones) and parking phases. Watches a pause and 30 faults every tick |

- The delivery robot has the same structure as [`example/trees/delivery.xml`](../example/trees/delivery.xml). The other five are trees for made-up robot-contest rules. `scenarios/generate.py` writes the kodama and BT.CPP XML and specs for libraries that cannot read XML (`trees/spec/scenarios/`, with the environment changes as `event` lines). bt.cc, BrainTree, beehive and py_trees build the tree from the spec (`src/common/contest.hpp`, `python/py_trees_benchmark.py`)
- The contest leaves are `Work` (finishes in `ticks` ticks; does not advance while `hold` is non-zero), `WaitFor` (waits until `flag` is positive, fails after `budget` ticks), `Try` (takes `ticks` ticks and fails every other attempt), `ChargeTo` (raises `level` by 1 per tick) and `Compute` (`out = (a * 7 + b) % mod`; a one-tick `SyncAction`)
- Passing group names to `bench_compare` measures only those groups (e.g. `bench_compare shooter team`)
- Outcomes differ because of these behaviours:
  - kodama advances only one Action per tick, so each Action switch lags the others by one tick. Keep in mind that the amount of work done differs when comparing time per tick
  - `Retry` in bt.cc and py_trees retries on the next tick (BT.CPP and BrainTree retry in the same tick)
  - bt.cc and BrainTree have no halt and detect interruption as "not ticked on the previous tick"
  - py_trees' `Parallel` fails as soon as one child fails (BT.CPP's `ParallelAll` waits for all children)
- The five contests also measure kodama with `Compute` registered as an `Action` (`kodama_all_action`), to show how making one-tick leaves `SyncAction` changes the weight of a tick (p99, max) and the score. p99 can be higher with SyncAction (factory line 467 ns vs 418 ns), but the score is higher (relay 1810 vs 1451, team match 5751 vs 4566) and time per point is lower (team match 2.9 μs vs 3.6 μs)

#### Delivery robot

`scenarios/delivery.xml`

Picks up items from a conveyor and carries them to a shelf, interrupting the work to charge when the battery runs low. Uses SubTree (argument remapping), `Timeout`, `Retry`, `Script` and output ports; the only condition checked every tick is the battery. kodama's `While` is written as `ReactiveSequence` + `Inverter` in BT.CPP, and `If` as `_skipIf`.

- `MoveTo` finishes in `ticks` ticks (40 ticks to the conveyor and shelf, 30 ticks to the charger)
- Sensors update every 10 ticks. The battery drops by 1 (rises by 3 while charging). An item arrives on the conveyor every 120 ticks and disappears when grasped
- `Grasp` fails every other attempt and is retried by `Retry`
- Below 30 battery, the work is interrupted and the robot charges to 90. If interrupted while holding an item, it delivers it without picking up again

![delivery](results/charts/delivery.svg)

Over 200,000 ticks, BT.CPP, bt.cc, BrainTree and py_trees deliver 1191 items and kodama 1363. kodama advances only one Action per tick, so each switch between Actions lags the others by one tick, which shifts the charging cycle relative to item arrival. Time per delivery (mean tick time × 200,000 ÷ deliveries) is 241 μs for BT.CPP and 5.9 μs for kodama, 41x, close to the per-tick comparison (36x on the mean).

#### Ball shooter

`scenarios/shooter.xml`

A fixed launcher shoots loaded balls at the lit target. Everything stops while paused (checked every tick).

- A ball is loaded every 40 ticks. If none comes within 200 ticks, it starts over
- There are 3 targets, and the lit one changes every 500 ticks. It picks the lit target, aims for 6 ticks and shoots in 3. It scores if the target is still lit when it shoots
- A pause of 50 ticks comes every 3000 ticks

![shooter](results/charts/shooter.svg)

p50 is 33 ns for kodama, 78 ns for BrainTree and 892 ns for BT.CPP. Every library except `kodama_all_action` scores 5000; time per point (mean tick time × 200,000 ÷ score) is 1.4 μs for kodama and 41 μs for BT.CPP (29x).

#### Line-trace relay

`scenarios/relay.xml`

Visits 12 checkpoints in order; at each it computes the next stop, moves, reads the baton and records it. One lap scores. It does not run after the time limit (checked every tick).

- Moving takes 8 ticks and stops while an obstacle is present (20 ticks every 230 ticks)
- The baton value changes every 10 ticks
- A match is 18,000 ticks; after 17,000 ticks it does not run until the next match

![relay](results/charts/relay.svg)

p50 is 33 ns for kodama, 77 ns for BrainTree and 902 ns for BT.CPP. Time per point is 4.3 μs for kodama and 120 μs for BT.CPP (28x). kodama scores 1810 and the others 2047, as each Action switch costs one more tick.

#### Treasure hunt

`scenarios/treasure.xml`

Searches 16 cells in order, digs at the treasure cell and brings it back. Below 30 battery it stops (checked every tick), moves to the charger and charges to 90.

- Moving to a cell takes 3–6 ticks. Searching takes 2 ticks, fails every other attempt and is retried up to 3 times by `Retry`
- The treasure cell changes every 6000 ticks. At the treasure cell it digs for 4 ticks, brings it back in 12 and scores
- The battery drops by 1 every 10 ticks and charging adds 1 per tick

![treasure](results/charts/treasure.svg)

p50 is 33 ns for kodama, 69 ns for BrainTree and 1.4 μs for BT.CPP. Time per point is 2.8 μs for kodama and 93 μs for BT.CPP (33x).

#### Factory line

`scenarios/factory.xml`

Each of the 5 lines runs a conveyor, colour sorting and inspection at the same time with `ParallelAll`. The score is the number of sorted parts.

- Conveyor: moves one part every 4 ticks; stops while jammed (20 ticks every 410 ticks)
- Sorting: waits for a part (every 50 ticks), moves the arm to the bin for its colour (4 colours, changing every 30 ticks) and drops it in. A bin is full at 8 and is swapped in 6 ticks
- Inspection: waits for the inspection signal (every 90 ticks), takes a picture (fails every other attempt, up to 3 tries with `Retry`) and records pass or fail

![factory](results/charts/factory.svg)

p50 is 62 ns for kodama, 139 ns for BrainTree and 2.0 μs for BT.CPP. Time per point is 1.8 μs for kodama and 64 μs for BT.CPP (36x).

#### Team match

`scenarios/team.xml`

A match is 18,000 ticks: the first 1500 ticks are the autonomous phase (visiting 16 points), parking from 16,500 ticks, and the collection phase in between. A pause and 30 faults are checked every tick; any of them stops everything. Below 30 battery it stops collecting and charges.

- Collection: picks one of 64 zones from the time and the number of balls held, and runs the zone's SubTree. It moves to the zone (stopping while the opponent is close), waits for a refill if there is no ball (giving up after 30 ticks), grasps (up to 3 tries with `Retry`) and leaves
- With 3 balls it carries them to the goal (fails every other attempt, up to 2 tries with `Retry`) and scores one point per ball. Parking scores 5
- A pause of 100 ticks every 9000 ticks; each fault for 20 ticks every 30,000 ticks. Each zone gets a ball every 400 ticks
- kodama expands the 64 zone SubTrees at build time; BT.CPP keeps SubTree nodes and remaps their arguments

![team](results/charts/team.svg)

p50 is 64 ns for kodama, 760 ns for BrainTree and 12.7 μs for BT.CPP. kodama stays at the same cost per tick as with 11 nodes, while BT.CPP grows with the tree. Time per point is 2.9 μs for kodama and 422 μs for BT.CPP (145x).

## Differences between libraries

- bt.cc's `Sequence` and `Selector` re-evaluate from the first child every tick (BT.CPP's Reactive variants). BT.CPP's `Sequence` and `Fallback` correspond to `StatefulSequence` and `StatefulSelector`
- BrainTree has no reactive composites, `Timeout` or `Retry`, so they are written here like the leaves (`src/engines/brain_tree/nodes/`)
- bt.cc, BrainTree and beehive have no halt, so interrupted nodes keep their intermediate state. Our leaves and the stateful library nodes (wrapped in `RestartAfterInterruption`) start over when they were not ticked on the previous tick
- beehive keeps the resume position only for the outermost composite, so nested Sequences cannot resume midway. Of the scenarios, only the ball shooter and line-trace relay, where every leaf that can be Running is a direct child of the outermost Sequence, can be written. Conditions checked every tick are split into a separate tree, as beehive's README suggests, and run before the task tree every tick (`Check<N>` keeps no resume position and is evaluated from the root every tick). Composites are `std::function`s and allocate once per composite per tick
- py_trees is Python. Measured the same way as the C++ side

## Tree definitions

Trees with the same id in `trees/kodama/` and `trees/btcpp/` behave the same. Since kodama calls conditions inside `If`/`While` expressions, trees with conditions (`Check<N>` in `depth`) differ in structure. BT.CPP's XML has no variable declarations, so initial values are read from kodama's `<Variable>` and set on BT.CPP's blackboard. The other libraries build trees with the same behavior in code.

In the CSV, `group` is the file name, `label` is the tree id without its size, and `n` is the size (0 for cases without one). Charts go to `charts/<group>_<label>.svg` for sized cases and `charts/<group>.svg` otherwise.

Leaf nodes are provided under the same names for each library (one node per file, `src/engines/*/nodes/`). In kodama, conditions (`IsPositive`, `IsBatteryLow`) are registered as `Condition`.

| Node | Behavior |
| --- | --- |
| `Noop` | Always Success |
| `Running` | Always Running |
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
