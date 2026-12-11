# Design

English | [日本語](design_ja.md)

An overview of kodama's architecture.

## Goals and assumptions

- A general-purpose behavior tree for robots. Compatibility with BehaviorTree.CPP (BT.CPP) is out of scope
- Target environment: Linux PC + ROS 2 Jazzy (Ubuntu 24.04 / GCC 13). C++20
- Keep the cost of a tick negligible relative to the control period (up to ~1 kHz)
- Not compatible with Groot2. Visualization will be provided separately

### BT.CPP bottlenecks and kodama's approach

Bottlenecks found by measuring BT.CPP 4.11.1, and how kodama addresses them.

| BT.CPP issue | Measured | kodama |
| --- | --- | --- |
| Fixed cost per node (4 clock reads, ~5 mutex locks, state-change notifications) | ~180 ns/tick for an empty node | A node tick is one virtual call. No per-node mutex, clock read or notification |
| Reactive nodes re-evaluate every condition as a node on every tick | ~200x with 256 conditions | No reactive nodes. Conditions checked every tick are combined into a `While` expression and evaluated as a compiled expression tree |
| `getInput` resolves the port every call and parses literals every tick | Heap allocation on every literal read | Ports are resolved at creation; literals are converted once at creation |
| `Timeout`, `Delay` and `Sleep` each own a thread | `Timeout` ~7.6 μs/tick | No threads; only clock comparisons |
| Every tick walks from the root to the running node | ~24 μs/tick at depth 200 | Running nodes are kept on a strand; the next tick resumes from its tip |

## Overview

```mermaid
flowchart LR
  subgraph other["Other threads (ROS callbacks, etc.)"]
    sensor_callback[Sensor callback]
  end
  subgraph tickthread["Tick thread (single)"]
    inbox[(inbox)]
    tick["Tree::tick()"]
    strand["Strand::tick<br/>resume from tip"]
    nodes["Node<br/>tick / next / halt"]
    actions["Action::on_start() / on_tick() / on_halt()<br/>user code"]
    conditions["Condition::evaluate()<br/>inside If / While expressions"]
    blackboard[(Blackboard<br/>typed slots)]
  end
  sensor_callback -- "post&lt;T&gt;(key, value)" --> inbox
  sensor_callback -- "wake()" --> tick
  inbox -- "applied at the start of a tick" --> blackboard
  tick --> strand --> nodes
  nodes --> actions
  nodes --> conditions
  actions -- "In&lt;T&gt; pointer / Out&lt;T&gt;::set()" --> blackboard
  conditions -- "In&lt;T&gt; pointer" --> blackboard
```

## Layers

The core is a static library, `libkodama`. Public headers live in `include/kodama/` (non-API parts in `include/kodama/detail/`); implementation and internal headers in `src/`. Dependencies point one way, from top to bottom.

```mermaid
flowchart BT
  core["core<br/>Status, Error, parse"]
  blackboard["blackboard<br/>Slot, Blackboard"]
  component["component<br/>Component, In / Out, Context, Condition"]
  runtime["runtime<br/>Node, Strand, Tree, Inbox, Waker<br/>Action, Decorator, Control"]
  script["script<br/>parser, semantic analysis, compiler"]
  builtin["builtin<br/>built-in control nodes and Actions"]
  builder["builder<br/>TreeBuilder, Analyzer, Optimizer, Generator, XML parser"]
  blackboard --> core
  component --> blackboard
  runtime --> component
  script --> blackboard
  builtin --> runtime
  builtin --> script
  builder --> builtin
```

- **component**: Port declarations and `Condition`, which is called inside expressions. Independent of how execution works
- **runtime**: What runs on a strand (`Node`, `Action`, `Decorator`, `Control`) and what drives it (`Strand`, `Tree`)
- **builtin**: Built-in nodes, implemented on top of runtime. Used only by builder
- **builder**: Builds a `Tree` from a definition file. The intermediate representation stays inside builder and does not exist at runtime

The layer boundary is "does it run on a strand". So `Condition` belongs to component and `Action` to runtime.

## Separation of build and execution

Parsing, checking and optimizing the definition, creating leaves and resolving ports all finish in `TreeBuilder::build`. A tick performs no name lookups, type checks, heap allocations or error reporting.

```mermaid
flowchart LR
  x["trees.xml"] --> p["XML parser"] --> a["Analyzer<br/>SubTree expansion, checks, type inference"] --> o["Optimizer"] --> g["Generator"] --> t["Tree"]
```

- Stages: [build_pipeline.md](build_pipeline.md). Optimization: [optimization.md](optimization.md)
- Building runs once at startup (~0.2 ms for a 38-node tree). Ahead-of-time C++ code generation showed no difference in tick performance and is not used
- To reload a definition, call `build` again and swap the `Tree`. The application decides when (switching automatically during execution is dangerous on real hardware)
- `kodama_check_trees()` checks syntax, structure and scripts of definition files at build time

### Static typing of trees

Each tree is closed over its own keys, and the types of all keys are fixed without looking into other trees. Types are inferred from ports, `<Variable>` and script assignments. A SubTree call checks its arguments only against the callee's signature (key types and whether each key is written).

- Type errors are reported at build time with the location in the definition file
- At runtime types are already fixed, so blackboard values are read through pointers without casts
- SubTrees are expanded at build time. The executor knows nothing about SubTrees

## Leaves: Action, SyncAction and Condition

| | `Action` | `SyncAction` | `Condition` |
| --- | --- | --- | --- |
| Written as | an XML element | an XML element | a call inside `If` / `While` expressions |
| Hooks | `on_start`, `on_tick`, `on_halt` | `NodeResult tick()` (finishes with `done()`) | `bool evaluate()` |
| Running | can return | never returns | never returns |
| Strand | pushed | pushed and popped at once | not pushed |
| One per tick | counted | not counted | not counted |

Like a Decorator or Control, a `SyncAction` writes `tick()` and finishes with `done(Status::Success)` or `done(Status::Failure)`. Use it for work that never runs over ticks and never needs stopping, such as reading a sensor value or computing a goal. It never stays on the strand, so it cannot watch with `enable_check()`.

Because conditions are calls inside expressions rather than tree nodes, checking conditions every tick is a sequence of function calls without entering or leaving nodes. The optimizer folds expressions assuming they have no side effects, so a Condition must not have side effects.

## Blackboard and ports

- The blackboard maps key names to typed slots. Lookups by name happen only at build time
- Ports `In<T>` / `Out<T>` are a single pointer to a slot. A read follows one pointer
- Literals are converted once at build time and stored in unnamed slots
- Slots for new keys are allocated together in one region at build time

## Execution model

### Strand

Running nodes are kept on a **strand** (a stack with the root at the bottom), and the next tick resumes from its tip. While running, the cost is "number of guarding nodes on the path + tick of the tip", independent of tree depth.

- A node has `tick()`, `next(Status)` and `halt()`, which return one of "push a child", "stay Running" or "finish with a Status". There is no recursion; execution is a loop of pushes and pops on the strand
- Nodes that must check every tick (`Timeout`, `While`) are checked before the tip, from the root outward. If one finishes, everything above it is halted
- `Parallel` keeps a separate strand per child
- Strand capacity is fixed to the maximum tree depth. No heap allocation during a tick
- Nodes are placed in pre-order in a single region owned by `Tree`, so parents and children are close in memory

### One Action per tick

A strand ticks at most one Action per tick. A tick is treated as one control period, which keeps the work per tick even. A second Action is only pushed and starts on the next tick. A `SyncAction` (including `AlwaysSuccess` / `AlwaysFailure`), `Script` and constants produced by the optimizer finish at once, do not count, and run in the same tick.

### Time

`Context::now()` reads the clock only on the first call in a tick and caches it afterwards. `Timeout` and `Delay` use no threads, only clock comparisons.

### Execution model comparison

A record of four execution models compared on the previous executor (2026-12-02, `bench/results/2026-12-02_engine_comparison.csv`). The previous executor adopted "hybrid". The current executor pushes even newly entered parts onto the strand without recursion, close to "strand".

| Model | Description | Result |
| --- | --- | --- |
| Recursive | Recurse from the root every tick | Fastest for trees that finish immediately. Proportional to depth even while running (~1.5 μs at depth 200) |
| SuperNode | Reactive, Timeout and Parallel each own a stack; recursion only between them | Fastest for Parallel. Slow with many checkpoints (~1.2 μs with 100). ~3x slower than recursive for trees that finish immediately |
| Strand | The path is one stack with checkpoints as markers. Newly entered parts are stack operations too | Nearly fastest while running. ~3x slower than recursive for trees that finish immediately |
| Hybrid | Recurse into newly entered parts; when Running, record the path and resume as a strand | On par with recursive for trees that finish immediately (+5–10%), on par with strand while running (~7 ns at depth 200) |

## Threading model

- Only one thread ticks. The blackboard must not be accessed directly from other threads
- Other threads send writes with `Tree::post<T>(key, value)`, applied at the start of the next tick. The `Inbox` is lock-free (lock-free senders, wait-free tick side)
- `Tree::wake()` immediately wakes a loop waiting in `Tree::sleep(duration)`

## Performance

See [`bench/README.md`](../bench/README.md).

## Known limitations

### Not implemented

- `WhileDoElse`
- Pre/post condition attributes (`_skipIf`, etc.). Use `If` / `While` instead
- Control node parameters (`milliseconds`, etc.) accept integer literals only
- ROS 2 integration (`kodama_ros`)
- Visualization

### Implementation limits

- Exceptions thrown by an Action or Condition propagate out of `Tree::tick()`. State consistency is not guaranteed
- `post()` allocates once on the heap per call
- `Tree` is neither copyable nor movable. Use `std::unique_ptr<Tree>` to pass it around
