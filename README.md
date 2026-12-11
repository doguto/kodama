# kodama(木魂)

English | [日本語](README_ja.md)

**Behavior tree library for robot control**

![Tick latency on a delivery robot tree](bench/results/tick_latency.svg)

On a delivery robot tree, about **40x** faster ticks (p50) than BehaviorTree.CPP, and about 1.6x faster than BrainTree.

Details: [bench/README.md](bench/README.md)

## Concept

- Minimal per-tick overhead such as mutexes and timers
- Stack-based data structure that avoids nested function calls
- Error detection by static analysis at initialization
- Optimization at initialization


## Requirements

- C++20 (GCC 13 or later, Clang 18 or later)
- CMake 3.16 or later
- No ROS dependency. Also builds with colcon

## Build

```bash
# CMake
cmake -S kodama -B build && cmake --build build && ctest --test-dir build

# colcon (in a ROS 2 Jazzy workspace)
colcon build --packages-select kodama
```

## Install

```bash
# curl: builds and installs into ~/.local (change with PREFIX / KODAMA_VERSION)
curl -fsSL https://raw.githubusercontent.com/doguto/kodama/main/install.sh | sh

# CMake: from a clone of this repository
cmake -S kodama -B build -DKODAMA_BUILD_TESTS=OFF && cmake --build build && cmake --install build
```

```cmake
find_package(kodama 0.1 REQUIRED)
target_link_libraries(app PRIVATE kodama::kodama)

# Check tree definition files at build time. app fails to build if they contain errors
kodama_check_trees(app FILES trees.xml)
```

If `find_package` cannot find it, add `-DCMAKE_PREFIX_PATH=$HOME/.local`.

## Benchmark

`bench/` contains a comparison benchmark against BehaviorTree.CPP, bt.cc, BrainTree, beehive and py_trees (requires `behaviortree_cpp`).

```bash
# fetches bt.cc, BrainTree and beehive; install py_trees with pip
cmake -S bench -B build-bench && cmake --build build-bench
./build-bench/bench_compare > compare.csv
python3 bench/python/py_trees_benchmark.py > py_trees.csv
python3 bench/plot.py bench/results compare.csv py_trees.csv
```

## Usage

```cpp
#include <kodama/kodama.hpp>
using namespace kodama;

struct IsTargetVisible : Condition {
  In<bool> visible{this, "visible"};
  bool evaluate() override { return *visible; }
};

struct Approach : Action {
  In<double> speed{this, "speed", 0.5};  // 0.5 if omitted
  void on_start() override { /* once on entry: pick a target */ }
  Status on_tick() override { /* send commands */ return Status::Running; }
  void on_halt() override { /* stop */ }
};

// A leaf that finishes at once. It never returns Running, so it runs in the same tick as the leaves around it
struct SetGoal : SyncAction {
  Out<double> goal{this, "goal"};
  NodeResult tick() override { goal.set(1.0); return done(Status::Success); }
};

int main() {
  TreeBuilder builder;
  builder.register_condition<IsTargetVisible>("IsTargetVisible");
  builder.register_node<Approach>("Approach");
  builder.register_node<SetGoal>("SetGoal");

  // Checking the definition, creating leaves and resolving ports all happen here
  auto blackboard = std::make_shared<Blackboard>();
  blackboard->set("target_visible", false);
  // text is the content of trees.xml. The application reads the file. "trees.xml" is the name used in error messages
  auto tree = builder.build({{text, "trees.xml"}}, "Main", blackboard);

  // From a sensor callback (another thread)
  //   tree->post<bool>("target_visible", true);
  //   tree->wake();

  // build prepares the root, which is entered on the first tick. A finished tree stays stopped; call initialize() to restart it
  while (true) {
    if (tree->tick() != Status::Running) tree->initialize();
    tree->sleep(std::chrono::milliseconds(10));  // wake() returns immediately
  }
}
```

See [example/](example/) for a complete example.

### Tree definition file

```xml
<Kodama>
  <Tree id="Main">
    <While if="IsTargetVisible(visible: target_visible)">
      <SubTree id="Approach" speed="0.8"/>
    </While>
  </Tree>
  <Tree id="Approach">
    <Timeout milliseconds="3000">
      <Approach speed="{speed}"/>
    </Timeout>
  </Tree>
</Kodama>
```

Rebuild a Tree from the definition file and swap it in as follows.

```cpp
auto next = builder.build({{text, "trees.xml"}}, "Main", blackboard);  // throws on failure; the old tree is kept
tree->halt();
tree = std::move(next);  // the same Blackboard is passed, so its values carry over
```

Trees can be split across files. The files passed together form one set: SubTree can refer to a tree in another file, and tree ids must be unique across all files.

```cpp
auto tree = builder.build({{main_text, "main.xml"}, {approach_text, "approach.xml"}}, "Main", blackboard);
```

```cmake
kodama_check_trees(app FILES main.xml approach.xml)  # checks the files built together as one set
```

### Script

Conditions and assignments are written in a small expression language.

```xml
<Kodama>
  <Tree id="Main">
    <!-- declare variables whose type cannot be inferred, e.g. ones set from outside -->
    <Variable name="detected_count" type="int"/>
    <Variable name="holding" type="bool"/>

    <Sequence>
      <Script code="caught := detected_count; retry := 0"/>
      <Fallback>
        <If if="caught == 1" else="Failure"> ... </If>
        <If if="caught == 2 &amp;&amp; retry &lt; 3" else="Failure"> ... </If>
      </Fallback>
      <While if="!IsBatteryLow(battery: battery, threshold: 0.3) &amp;&amp; !holding"> ... </While>
    </Sequence>
  </Tree>
</Kodama>
```

## Documentation

Usage: [guide/](guide/README.md).

Design and internals: [docs/](docs/README.md).

## License

[MIT](LICENSE)
