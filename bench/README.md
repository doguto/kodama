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
| [py_trees](https://github.com/splintered-reality/py_trees) | 2.6.0 (Python 3.12) | code ([`python/py_trees_benchmark.py`](python/py_trees_benchmark.py)) |

## Environment

OS: Windows 11 Pro 22H2 22621.2215, WSL2 Ubuntu 22.04.3 LTS
CPU: Intel Core i7-13700H (6 P-cores, 8 E-cores, 20 threads)
Compiler: GCC 15.2 (Release)

Median of 50 runs with CPU pinning. The interquartile range per case is about 17% of the median (3–6% for the delivery robot's p50, 25% for bt.cc only), mostly from slow speed drift during the run (presumably thermal).

## Cases

| Kind | Trees | Measures |
| --- | --- | --- |
| [Operations](#operations) | `trees/*/operations/` | Time per tick of small trees that isolate one operation |
| [Scenarios](#scenarios) | `trees/*/scenarios/` | Distribution of tick times over 200,000 ticks of a robot tree |

Cases a library cannot express are shown as "not available" in the charts (see [Differences between libraries](#differences-between-libraries)).

### Operations

#### Traversal

`operations/traverse.xml`

| id | Content |
| --- | --- |
| `Leaf` | A single leaf |
| `Wide<N>` | N Noops under a Sequence. kodama ticks only one Action per tick, so one tick advances a single Noop (the other libraries run all N). Not the same amount of work |
| `Deep<N>` | N nested Sequences with a Noop at the tip. kodama's optimizer reduces it to a single leaf |

![traverse](results/charts/traverse.svg)
![traverse wide](results/charts/traverse_wide.svg)
![traverse deep](results/charts/traverse_deep.svg)

#### Resuming from Running

`operations/resume.xml`

| id | Content |
| --- | --- |
| `Deep<N>` | N nested Sequences; the leaf at the tip keeps returning Running |

kodama resumes from the tip of the running path, so the cost is constant regardless of depth.

![resume deep](results/charts/resume_deep.svg)

#### Condition evaluation

`operations/guard.xml`

N conditions followed by a Running Action. In kodama, conditions are not leaves but calls inside the expression of `If`/`While`, e.g. `IsPositive(x: x) && ...`.

| id | Other libraries | kodama |
| --- | --- | --- |
| `Sequence<N>` | Sequence (evaluated on entry only) | `If` |
| `Reactive<N>` | Reactive Sequence (evaluated every tick) | `While` |

![guard sequence](results/charts/guard_sequence.svg)
![guard reactive](results/charts/guard_reactive.svg)

#### Port read/write

`operations/port.xml`

| id | Content |
| --- | --- |
| `ReadBlackboard` | Read from a blackboard key (`{k}`) |
| `Write` | Write to an output port |

![port](results/charts/port.svg)

#### Leaf start, finish and halt

`operations/lifecycle.xml`

| id | Content |
| --- | --- |
| `StartAndSucceed` | Enter a leaf every tick; it succeeds in one tick |
| `Halt` | A condition becomes false every other tick and halts the Running work each time (kodama: `While`, others: a reactive Sequence) |

![lifecycle](results/charts/lifecycle.svg)

#### Decorator

`operations/decorator.xml`

| id | Content |
| --- | --- |
| `TimeoutNoop` | A Noop wrapped in a Timeout |

![decorator](results/charts/decorator.svg)

### Scenarios

#### Delivery robot

`scenarios/delivery.xml`

Same structure as [`example/trees/delivery.xml`](../example/trees/delivery.xml). Picks up items from a conveyor and carries them to a shelf, interrupting the work to charge when the battery runs low. Uses SubTree (argument remapping), `Timeout`, `Retry`, `Script` and output ports; the only condition checked every tick is the battery. kodama's `While` is written as `ReactiveSequence` + `Inverter` in BT.CPP, and `If` as `_skipIf`.

- `MoveTo` finishes in `ticks` ticks (40 ticks to the conveyor and shelf, 30 ticks to the charger)
- Sensors update every 10 ticks. The battery drops by 1 (rises by 3 while charging). An item arrives on the conveyor every 120 ticks and disappears when grasped
- `Grasp` fails every other attempt and is retried by `Retry`
- Below 30 battery, the work is interrupted and the robot charges to 90. If interrupted while holding an item, it delivers it without picking up again

![delivery](results/charts/delivery.svg)

Over 200,000 ticks, BT.CPP, bt.cc, BrainTree and py_trees deliver 1191 items and kodama 1363. kodama advances only one Action per tick, so each switch between Actions lags the others by one tick, which shifts the charging cycle relative to item arrival. Time per delivery (mean tick time × 200,000 ÷ deliveries) is 280 μs for BT.CPP and 5.9 μs for kodama, 48x, close to the per-tick comparison (42x on the mean).

#### Reactive tree with 30 conditions

`scenarios/robot.xml`

A stress test with many condition nodes evaluated every tick. BT.CPP uses 66 nodes (30 reactive conditions, a 30-step task, waiting); kodama uses 38 nodes with the same behavior written with `While` and conditions inside expressions. Percentiles of tick time over 200,000 ticks. Most of the cost per tick is evaluating 20 conditions, so the result is close to `Reactive<N>` in [Condition evaluation](#condition-evaluation).

- Each step of the task finishes in 10 ticks; after 30 steps it starts over
- Sensor values (`c*`) change every 10 ticks
- Every 1000 ticks an emergency stop (`e*`) is raised for 50 ticks, interrupting the task. After release, the task starts over

![robot](results/charts/robot.svg)

## Differences between libraries

- bt.cc's `Sequence` and `Selector` re-evaluate from the first child every tick (BT.CPP's Reactive variants). BT.CPP's `Sequence` and `Fallback` correspond to `StatefulSequence` and `StatefulSelector`
- BrainTree has no reactive composites, `Timeout` or `Retry`, so they are written here like the leaves (`src/engines/brain_tree/nodes/`). `TimeoutNoop` is excluded
- bt.cc, BrainTree and beehive have no halt, so interrupted nodes keep their intermediate state. Our leaves and the stateful library nodes (wrapped in `RestartAfterInterruption`) start over when they were not ticked on the previous tick
- beehive keeps the resume position only for the outermost composite, so nested Sequences cannot resume midway. The delivery robot cannot be written and is excluded. Conditions checked every tick are split into a separate tree, as beehive's README suggests, and run before the task tree every tick. It has no Timeout either, so `TimeoutNoop` is excluded. Composites are `std::function`s and allocate once per composite per tick
- py_trees is Python. Measured the same way as the C++ side

## Tree definitions

Trees with the same id in `trees/kodama/` and `trees/btcpp/` behave the same. Since kodama calls conditions inside `If`/`While` expressions, trees with conditions (`guard`, `Halt` in `lifecycle`, `robot`) differ in structure. BT.CPP's XML has no variable declarations, so initial values are read from kodama's `<Variable>` and set on BT.CPP's blackboard. The other libraries build trees with the same behavior in code.

In the CSV, `group` is the file name, `label` is the tree id without its size, and `n` is the size (0 for cases without one). Charts go to `charts/<group>_<label>.svg` for sized cases and `charts/<group>.svg` otherwise.

Leaf nodes are provided under the same names for each library (one node per file, `src/engines/*/nodes/`). In kodama, conditions (`Alternate`, `IsPositive`, `IsBatteryLow`) are registered as `Condition`.

| Node | Behavior |
| --- | --- |
| `Noop` | Always Success |
| `Running` | Always Running |
| `Counter` | Success on the `limit`-th tick after entry, Running until then |
| `Alternate` | Alternates Success and Failure (in kodama, a condition alternating true and false on each evaluation) |
| `IsPositive` | Success if input `x` > 0 (true in kodama) |
| `ReadInteger` | Reads input `in` and succeeds |
| `WriteInteger` | Writes a different value to output `out` each time and succeeds |
| `IsBatteryLow` | Success if input `battery` < `threshold` (true in kodama) |
| `MoveTo` | Reads `goal` on entry; Success on the `ticks`-th tick, Running until then |
| `WaitForItem` | Success if input `visible` > 0, Running until then |
| `Grasp` | Failure every other time. On success, writes 1 to output `holding` |
| `Charge` | Running until input `battery` reaches `target`, writing 1 to output `charging`. 0 on finish and on halt |

## Measuring and regenerating charts

Requires `behaviortree_cpp`. CMake fetches bt.cc, BrainTree and beehive at pinned commits. `results/latest.csv` is the per-case median of 50 alternating runs each of `bench_compare` and `py_trees_benchmark.py` under the following conditions.

- Windows: with WSL running, run `(Get-Process vmmemWSL).ProcessorAffinity = [IntPtr]0x554` as administrator to pin the VM to P-cores (LP2/4/6/8/10). `wsl --shutdown` resets it
- WSL: pin to one vCPU with `taskset -c 2`
- No other heavy workloads

```bash
cmake -S bench -B build-bench && cmake --build build-bench
taskset -c 2 ./build-bench/bench_compare > compare.csv
pip install py_trees==2.6.0
taskset -c 2 python3 bench/python/py_trees_benchmark.py > py_trees.csv
python3 bench/plot.py bench/results compare.csv py_trees.csv   # latest.csv, charts/ and tick_latency.svg (for the top README). Pass CSVs from several runs to take the median
```

`results/2026-12-02_engine_comparison.csv` records the comparison used to choose kodama's execution model (recursive / SuperNode / strand / hybrid). See "Execution model comparison" in [`docs/design.md`](../docs/design.md).
