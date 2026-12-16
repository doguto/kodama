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

OS: Ubuntu 24.04.5 LTS (WSL2 on Windows 11)
CPU: Intel Core i7-13700H (the WSL VM pinned to P-cores)
Compiler: GCC 15.2 (Release)

Median of 10 runs pinned to one core. The interquartile range per case is about 7% of the median (excluding p99, p99.9 and max). p99 and above swing widely with interrupts.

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

With optimization on, kodama groups the run of Noops into one `SyncSequence` that ticks them in turn without pushing each onto the strand ([`docs/optimization.md`](../docs/optimization.md)). At N=1024, a pass takes 1.5 μs in kodama (about 1.5 ns per leaf), 2.0 μs in BrainTree, 3.5 μs in beehive, 35 μs in bt.cc and 126 μs in BT.CPP.

![wide sequence](results/charts/wide_sequence.svg)

#### Depth

`operations/depth.xml`

| id | Content | kodama | Other libraries |
| --- | --- | --- | --- |
| `Sequence<N>` | N nested Sequences; the leaf at the tip keeps returning Running | `Sequence` | Sequence (resumes from the Running child) |
| `Check<N>` | N levels, each checking a condition every tick; the leaf at the tip keeps returning Running | `While` at each level | A reactive Sequence at each level (first child is the condition) |

Time per tick. To measure the execution model (strands) rather than the optimizer, kodama runs with optimization off (with it on, single-child Sequences are folded and `Sequence<N>` becomes a single leaf). BT.CPP reads at most 256 levels of XML nesting, so depth goes up to 200.

- `Sequence<N>`: kodama resumes from the tip of the running path, so it stays at about 5 ns regardless of depth. The other libraries walk down from the root to the Running child every tick, so the cost grows with depth (at depth 200: BrainTree 672 ns, BT.CPP 15.7 μs)
- `Check<N>`: every level's condition is evaluated every tick, so kodama also grows with depth (about 3.4 ns per level, 690 ns at depth 200). At depth 200: BrainTree 2.9 μs, bt.cc 7.6 μs, BT.CPP 50 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | Content |
| --- | --- |
| `Sequence<N>` | N Scripts (`x += 1`) under a Sequence |

Time per tick (the Sequence finishes in one tick in every library). To show the effect of build-time optimization, kodama is measured with optimization on and off. With it on, adjacent Scripts are merged into one ([`docs/optimization.md`](../docs/optimization.md)). BT.CPP uses its `Script` node. bt.cc, BrainTree, beehive and py_trees have no scripting, so the same work is a C++ / Python leaf (`Increment`), which favors them since nothing is interpreted.

At N=256, kodama takes 504 ns with optimization and 1.5 μs without (3.0x). It is faster than beehive's C++ leaves (761 ns). BT.CPP allocates once per Script and takes 86 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | Content |
| --- | --- |
| `Nest<N>` | SubTrees nested N levels, passing key `x` as an argument at each level. The leaf at the tip (`Observe`) reads `x` and keeps returning Running |

Time per tick. kodama is measured with optimization on and off. kodama expands SubTrees at build time and resolves keys to slots (regardless of optimization). BT.CPP keeps a node and a blackboard per SubTree and connects arguments to the parent blackboard by remapping. Trees in bt.cc (`Subtree`) and beehive (`tree()`) take no arguments, so `x` is passed directly in code. BrainTree and py_trees have no SubTree mechanism and are excluded.

kodama stays at about 5 ns regardless of depth, with or without optimization. The other libraries grow with depth: at depth 200, beehive 196 ns, bt.cc 1.6 μs and BT.CPP 21.1 μs (about 105 ns per level, as reading a remapped key walks up the parent blackboards).

![subtree nest](results/charts/subtree_nest.svg)

### Scenarios

Six robot trees are run for 200,000 ticks to measure the distribution of tick times (mean, p50, p99, p99.9, max).

| Scenario | Tree | Nodes | Description |
| --- | --- | ---: | --- |
| [Delivery robot](#delivery-robot) | `scenarios/delivery.xml` | 15 | Picks up items from a conveyor and carries them to a shelf. Charges when the battery runs low |
| [Ball shooter](#ball-shooter) | `scenarios/shooter.xml` | 6 | Waits for a ball to be loaded, aims at the lit target and shoots |
| [Line-trace relay](#line-trace-relay) | `scenarios/relay.xml` | 17 | Grasps a baton at the start and line-traces through 3 signalled checkpoints to the goal |
| [Ball collector](#ball-collector) | `scenarios/collector.xml` | 42 | Visits 4 zones and carries any ball to the goal. Charges when the battery runs low |
| [Color sorter](#color-sorter) | `scenarios/sorter.xml` | 203 | Takes blocks from two feeders and sorts them into bins by colour |
| [Team match](#team-match) | `scenarios/match.xml` | 72 | Follows the referee's phases: an autonomous route, collecting and shooting, parking |

Nodes are counted in kodama's XML with SubTrees expanded.

#### Delivery robot

`scenarios/delivery.xml`. Uses SubTree (argument remapping), `Timeout`, `Retry`, `Script` and output ports. The only condition checked every tick is the battery.

![delivery](results/charts/delivery.svg)

Mean tick time is 28.6 ns for kodama and 1.4 μs for BT.CPP (49x).

#### Ball shooter

`scenarios/shooter.xml`. Checks the emergency stop every tick.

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

![shooter](results/charts/shooter.svg)

p50 is 28 ns for kodama, 34 ns for beehive, 56 ns for BrainTree, 223 ns for bt.cc and 942 ns for BT.CPP. BT.CPP allocates once per tick, kodama never.

#### Line-trace relay

`scenarios/relay.xml`. Checks the match time every tick.

![relay](results/charts/relay.svg)

p50 is 27 ns for kodama, 43 ns for beehive, 47 ns for BrainTree, 418 ns for bt.cc and 1.1 μs for BT.CPP. Mean tick time is 31.7 ns for kodama and 1.2 μs for BT.CPP (38x).

#### Ball collector

`scenarios/collector.xml`. Checks the battery every tick.

![collector](results/charts/collector.svg)

p50 is 29 ns for kodama, 44 ns for BrainTree, 509 ns for bt.cc and 1.3 μs for BT.CPP. Mean tick time is 37.1 ns for kodama and 1.4 μs for BT.CPP (38x).

#### Color sorter

`scenarios/sorter.xml`. Uses 18 SubTrees, `Switch5`, `ParallelAll`, `Fallback` + `If` and nested `While`s.

![sorter](results/charts/sorter.svg)

p50 is 34 ns for kodama, 106 ns for BrainTree, 1.8 μs for bt.cc and 2.6 μs for BT.CPP. p99.9 is 467 ns for kodama and 19 μs for BT.CPP, which allocates 4.5 times per tick (the colour string written to the blackboard, among others). Mean tick time is 60.7 ns for kodama and 2.9 μs for BT.CPP (48x).

#### Team match

`scenarios/match.xml`. Chooses the referee's phase with `Switch3` and checks the emergency stop every tick. kodama's `While` repeats its child within the same tick, so the outer `While` has `loop_count="1"`.

![match](results/charts/match.svg)

p50 is 33 ns for kodama, 88 ns for BrainTree, 677 ns for bt.cc and 2.7 μs for BT.CPP; p99.9 is 406 ns for kodama and 13 μs for BT.CPP, which allocates 7.2 times per tick. Mean tick time is 53.9 ns for kodama and 2.7 μs for BT.CPP (50x).

## Differences between libraries

- bt.cc's `Sequence` and `Selector` re-evaluate from the first child every tick (BT.CPP's Reactive variants). BT.CPP's `Sequence` and `Fallback` correspond to `StatefulSequence` and `StatefulSelector`
- BrainTree has no reactive composites, `Timeout` or `Retry`, so they are written here like the leaves (`src/engines/brain_tree/nodes/`)
- bt.cc, BrainTree and beehive have no halt, so interrupted nodes keep their intermediate state. Our leaves and the stateful library nodes (wrapped in `RestartAfterInterruption`) start over when they were not ticked on the previous tick
- beehive keeps the resume position only for the outermost composite, so nested Sequences cannot resume midway. Of the scenarios, only the ball shooter and line-trace relay, where every leaf that can be Running is a direct child of the outermost Sequence, can be written. Conditions checked every tick are split into a separate tree, as beehive's README suggests, and run before the task tree every tick (`Check<N>` keeps no resume position and is evaluated from the root every tick). Composites are `std::function`s and allocate once per composite per tick
- py_trees is Python. Measured the same way as the C++ side

