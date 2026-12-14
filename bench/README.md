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

Time until the Sequence finishes (one full pass). Noop is a `SyncAction` in kodama and a `SyncActionNode` in BT.CPP, so a pass takes one tick in every library.

With optimization on, kodama groups the run of Noops into one `SyncSequence` that ticks them in turn without pushing each onto the strand ([`docs/optimization.md`](../docs/optimization.md)). At N=1024, a pass takes 2.3 μs in kodama (about 2.3 ns per leaf), 2.6 μs in BrainTree, 4.7 μs in beehive, 44 μs in bt.cc and 188 μs in BT.CPP.

![wide sequence](results/charts/wide_sequence.svg)

#### Depth

`operations/depth.xml`

| id | Content | kodama | Other libraries |
| --- | --- | --- | --- |
| `Sequence<N>` | N nested Sequences; the leaf at the tip keeps returning Running | `Sequence` | Sequence (resumes from the Running child) |
| `Check<N>` | N levels, each checking a condition every tick; the leaf at the tip keeps returning Running | `While` at each level | A reactive Sequence at each level (first child is the condition) |

Time per tick. To measure the execution model (strands) rather than the optimizer, kodama runs with optimization off (with it on, single-child Sequences are folded and `Sequence<N>` becomes a single leaf). BT.CPP reads at most 256 levels of XML nesting, so depth goes up to 200.

- `Sequence<N>`: kodama resumes from the tip of the running path, so it stays at about 5 ns regardless of depth. The other libraries walk down from the root to the Running child every tick, so the cost grows with depth (at depth 200: BrainTree 943 ns, BT.CPP 23.9 μs)
- `Check<N>`: every level's condition is evaluated every tick, so kodama also grows with depth (about 4.5 ns per level, 890 ns at depth 200). At depth 200: BrainTree 3.7 μs, bt.cc 9.6 μs, BT.CPP 75 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | Content |
| --- | --- |
| `Sequence<N>` | N Scripts (`x += 1`) under a Sequence |

Time per tick (the Sequence finishes in one tick in every library). To show the effect of build-time optimization, kodama is measured with optimization on and off. With it on, adjacent Scripts are merged into one ([`docs/optimization.md`](../docs/optimization.md)). BT.CPP uses its `Script` node. bt.cc, BrainTree, beehive and py_trees have no scripting, so the same work is a C++ / Python leaf (`Increment`), which favors them since nothing is interpreted.

At N=256, kodama takes 575 ns with optimization and 1.9 μs without (3.3x). It is faster than beehive's C++ leaves (1.1 μs). BT.CPP allocates once per Script and takes 120 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | Content |
| --- | --- |
| `Nest<N>` | SubTrees nested N levels, passing key `x` as an argument at each level. The leaf at the tip (`Observe`) reads `x` and keeps returning Running |

Time per tick. kodama is measured with optimization on and off. kodama expands SubTrees at build time and resolves keys to slots (regardless of optimization). BT.CPP keeps a node and a blackboard per SubTree and connects arguments to the parent blackboard by remapping. Trees in bt.cc (`Subtree`) and beehive (`tree()`) take no arguments, so `x` is passed directly in code. BrainTree and py_trees have no SubTree mechanism and are excluded.

kodama stays at about 6 ns regardless of depth, with or without optimization. The other libraries grow with depth: at depth 200, beehive 254 ns, bt.cc 1.9 μs and BT.CPP 31.4 μs (about 155 ns per level, as reading a remapped key walks up the parent blackboards).

![subtree nest](results/charts/subtree_nest.svg)

### Scenarios

Six robot trees are run for 200,000 ticks to measure the distribution of tick times (mean, p50, p99, p99.9, max). The outcome after 200,000 ticks (deliveries or score) is printed to stderr to check that the libraries behaved alike.

| Scenario | Tree | Nodes | Description |
| --- | --- | ---: | --- |
| [Delivery robot](#delivery-robot) | `scenarios/delivery.xml` | 15 | Picks up items from a conveyor and carries them to a shelf. Charges when the battery runs low |
| [Ball shooter](#ball-shooter) | `scenarios/shooter.xml` | 6 | Waits for a ball to be loaded, aims at the lit target and shoots |
| [Line-trace relay](#line-trace-relay) | `scenarios/relay.xml` | 17 | Grasps a baton at the start and line-traces through 3 signalled checkpoints to the goal |
| [Ball collector](#ball-collector) | `scenarios/collector.xml` | 42 | Visits 4 zones and carries any ball to the goal. Charges when the battery runs low |
| [Color sorter](#color-sorter) | `scenarios/sorter.xml` | 203 | Takes blocks from two feeders and sorts them into bins by colour, bonus colour and defects. Handles jams, failed recognition, drops, full bins, charging and timeouts |
| [Team match](#team-match) | `scenarios/match.xml` | 72 | Follows the referee's phases: an autonomous route, collecting and shooting, parking |

Nodes are counted in kodama's XML with SubTrees expanded.

- The delivery robot has the same structure as [`example/trees/delivery.xml`](../example/trees/delivery.xml). Its leaves finish in a fixed number of ticks, and the bench changes the sensors every 10 ticks
- The other five are robot-contest trees written by hand, the way they would be written for a robot running ROS 2. The robot, the field and the referee are simulated in [`src/scenarios/robot.cpp`](src/scenarios/robot.cpp) (and [`python/robot.py`](python/robot.py) for py_trees), shared by every library:
  - Nav2, the arm and the launcher are action servers. `NavigateTo`, `LineTrace`, `Aim` and `MoveArm` are action clients: they send a goal when they start, poll it while Running and cancel it on halt
  - The gripper and the cameras are services (`Grasp`, `Release`, `Shoot`, `DetectTarget`, `DetectColor`), one tick each
  - Sensors and the referee are topics. Every 10 ticks their values are written to the tree the way a subscription callback would: `tree->post()` in kodama, the blackboard in BT.CPP, BrainTree and py_trees, member variables in bt.cc and beehive. The tree is ticked every tick (a 10 ms timer)
- Each tree loops by itself: `KeepRunningUntilFailure` + `ForceSuccess` in kodama and BT.CPP, `Repeat(-1)` in bt.cc, `Repeater` in BrainTree, `Repeat(num_success=-1)` + `FailureIsSuccess` in py_trees. beehive has no repeating node, so the caller starts the tree again when it finishes
- Leaves that finish at once (services, blackboard writes) are `SyncAction` in kodama and `SyncActionNode` in BT.CPP, so they run in the same tick as the node before them
- The leaves of each library are in `src/engines/*/robot/` and the trees in `trees/{kodama,btcpp}/scenarios/`, `src/engines/{bt_cc,brain_tree,beehive}/scenarios.cpp` and `python/robocon.py`
- Passing group names to `bench_compare` measures only those groups (e.g. `bench_compare shooter match`)
- Outcomes differ because of these behaviours:
  - kodama advances only one `Action` (a node that spans ticks) per tick, so after an `Action` finishes, the next `Action` starts one tick later than in the other libraries (`SyncAction`s run in the same tick). Keep in mind that the amount of work done differs when comparing time per tick
  - `Retry` in bt.cc and py_trees retries on the next tick (BT.CPP, BrainTree and kodama retry in the same tick)
  - bt.cc, BrainTree and beehive have no halt, so an interrupted goal is not cancelled: the robot keeps driving after time is up or during an emergency stop, until a new goal replaces it
  - bt.cc's `Case` is checked every tick, so the team match leaves a phase as soon as the referee changes it (kodama's `Switch` and BT.CPP's `Switch3` choose once)

#### Delivery robot

`scenarios/delivery.xml`

Picks up items from a conveyor and carries them to a shelf, interrupting the work to charge when the battery runs low. Uses SubTree (argument remapping), `Timeout`, `Retry`, `Script` and output ports; the only condition checked every tick is the battery. kodama's `While` is written as `ReactiveSequence` + `Inverter` in BT.CPP, and `If` as `_skipIf`.

- `MoveTo` finishes in `ticks` ticks (40 ticks to the conveyor and shelf, 30 ticks to the charger)
- Sensors update every 10 ticks. The battery drops by 1 (rises by 3 while charging). An item arrives on the conveyor every 120 ticks and disappears when grasped
- `Grasp` fails every other attempt and is retried by `Retry`
- Below 30 battery, the work is interrupted and the robot charges to 90. If interrupted while holding an item, it delivers it without picking up again

![delivery](results/charts/delivery.svg)

Over 200,000 ticks, BT.CPP, bt.cc, BrainTree and py_trees deliver 1191 items and kodama 1363. kodama advances only one Action per tick, so each switch between Actions lags the others by one tick, which shifts the charging cycle relative to item arrival. Time per delivery (mean tick time × 200,000 ÷ deliveries) is 344 μs for BT.CPP and 7.0 μs for kodama, 49x, close to the per-tick comparison (43x on the mean).

#### Ball shooter

`scenarios/shooter.xml`

A fixed launcher shoots loaded balls at the lit target. Everything stops during an emergency stop (checked every tick).

```xml
<While if="!emergency">
  <Sequence>
    <WaitFor signal="{loaded}"/>
    <DetectTarget target="{target}"/>
    <Aim target="{target}"/>
    <Shoot/>
  </Sequence>
</While>
```

- A ball is loaded every 40 ticks. There are 3 targets, and the lit one changes every 500 ticks. Aiming takes 6 ticks. It scores if the target it aimed at is lit when it shoots
- An emergency stop of 50 ticks comes every 3000 ticks

![shooter](results/charts/shooter.svg)

p50 is 44 ns for kodama, 52 ns for beehive, 86 ns for BrainTree, 290 ns for bt.cc and 1.4 μs for BT.CPP. Every library scores 5049. BT.CPP allocates once per tick, kodama never.

#### Line-trace relay

`scenarios/relay.xml`

Goes back to the start, grasps the baton, line-traces through 3 checkpoints, waiting for each signal to turn green, and puts the baton down at the goal. One delivery scores. It does not run after time is up (checked every tick).

- Driving to a checkpoint takes 15–30 ticks and stops while an obstacle is on the line (20 ticks every 230 ticks)
- A baton is placed at the start every 100 ticks. `Grasp` slips every other attempt and is retried up to 3 times. The signals change every 60 ticks
- A match is 18,000 ticks; after 17,000 ticks it does not run until the next match

![relay](results/charts/relay.svg)

p50 is 45 ns for kodama, 64 ns for beehive, 72 ns for BrainTree, 531 ns for bt.cc and 1.6 μs for BT.CPP. kodama scores 1036, BT.CPP, bt.cc and py_trees 1105, and BrainTree and beehive 1171: without halt, their robot keeps driving after time is up and arrives earlier in the next match. Time per point (mean tick time × 200,000 ÷ score) is 9.9 μs for kodama and 294 μs for BT.CPP (30x).

#### Ball collector

`scenarios/collector.xml`

Visits zones A–D in order. If a ball is there, it grasps it and carries it to the goal. Below 30 battery it stops (checked every tick), drives to the dock and charges to 90.

- Each zone gets a ball every 400–550 ticks. Driving takes 12–24 ticks
- The battery drops by 1 every 10 ticks and rises by 3 while charging at the dock

![collector](results/charts/collector.svg)

p50 is 46 ns for kodama, 66 ns for BrainTree, 678 ns for bt.cc and 2.0 μs for BT.CPP. Scores are 1687–1711. Time per point is 6.6 μs for kodama and 235 μs for BT.CPP (36x).

#### Color sorter

`scenarios/sorter.xml`

Goes to whichever of the two feeders has a block and is not jammed (A first; if neither has one, waits at A), grasps the block, reads its colour and puts it in a bin. The bonus colour named by the referee goes to the bonus bin (`Fallback` + `If`); otherwise `Switch5` picks the red, green, blue or yellow bin, and black (defective) blocks and blocks it could not recognise go to the reject bin. The SubTrees are `Sort`, `Pick` (x3), `Identify`, `Place` (x5), `SwapBin` (x5), `Reject` (x2) and `Recharge`.

- Picking: if the feeder is jammed, it drives to the button beside it, presses it with the arm (`MoveArm pose="press"`) and waits until the jam clears. If the feeder jams while it waits for a block, it starts over (`While`). It checks with `holding` that the grasp worked
- Recognition: on `unknown`, it turns the wrist (`MoveArm pose="rotate"`) and looks again, up to twice
- Placing: driving and moving the arm into the placing pose run at the same time (`ParallelAll`). While carrying, it checks `holding` every tick and starts over from the feeder if the block drops (`While`). A colour bin is full at 8 blocks, the bonus bin at 4. A full bin is taken back to the storage and an empty one is brought and put in its place, waiting for a refill if there is none. After placing, it checks with `holding` that the block has left the gripper
- When the battery falls below 30, it drops any block it holds into the reject bin and charges to 90 at the dock. During a timeout it goes back to the start and waits. Everything stops during an emergency stop
- Scoring: 1 point for a colour bin of the same colour, 2 for the bonus colour in the bonus bin, 1 for black in the reject bin. A block put in a full bin overflows and scores nothing

The simulated field:

- Blocks arrive at feeder A every 50 ticks and at B every 80 ticks, in a fixed colour order (red, green, blue, yellow, black). Driving takes 8–22 ticks, 3 ticks between a feeder and its button
- A jams every 700 ticks and B every 900 ticks; nothing arrives or can be grasped until the button is pressed
- Colour recognition returns `unknown` once in 7 calls. One block in 13 drops 15 ticks after it is grasped
- The bonus colour changes every 1000 ticks, when the referee empties the bonus bin. There are 3 spare bins, refilled every 1500 ticks
- A timeout of 100 ticks comes every 7000 ticks and an emergency stop of 50 ticks every 5000 ticks. The battery loses 1 every 10 ticks
- `WaitFor` takes `value` (default `true`) to wait for a sensor to become `false` (added to `WaitFor` in every library)

![sorter](results/charts/sorter.svg)

p50 is 45 ns for kodama, 125 ns for BrainTree, 2.0 μs for bt.cc and 2.3 μs for BT.CPP. p99.9 is 548 ns for kodama and 21 μs for BT.CPP, which allocates 4.5 times per tick (the colour string written to the blackboard, among others). Scores are 2640 for kodama, 2688 for BT.CPP and py_trees, 2715 for bt.cc and 2740 for BrainTree. Without emergency stops, timeouts, battery drain, drops and jams, BT.CPP, bt.cc and BrainTree all score 5004; the differences come from how interruptions are handled (halt or not, when `Retry` retries). Time per point is 5.4 μs for kodama and 182 μs for BT.CPP (34x).

#### Team match

`scenarios/match.xml`

A match is 18,000 ticks. The referee publishes the phase (`setup`, `auto` for 1500 ticks, `teleop`, `endgame` from 16,500 ticks). In `auto` it shoots two balls on a fixed route. In `teleop` it line-traces to a zone with a ball, picks it up and shoots it at the lit target, waiting at the centre when no ball is out; below 30 battery it charges. In `endgame` it parks. Everything stops during an emergency stop.

- Each of the 6 zones gets a ball every 400 ticks. Driving stops while the opponent is in the way (40 ticks every 310 ticks)
- An emergency stop of 100 ticks comes every 9000 ticks
- The tree chooses the phase with `Switch3` once and returns to the root, so the outer `While` has `loop_count="1"`. kodama's `While` repeats its child within the same tick, so with no limit a phase that finishes at once (`setup`) would loop forever in one tick

![match](results/charts/match.svg)

p50 is 52 ns for kodama, 125 ns for BrainTree, 888 ns for bt.cc and 4.1 μs for BT.CPP; p99.9 is 661 ns for kodama and 32 μs for BT.CPP, which allocates 7.2 times per tick. Scores are 2127–2217. Time per point is 7.5 μs for kodama and 357 μs for BT.CPP (48x).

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
