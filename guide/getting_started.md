# Getting started

English | [日本語](getting_started_ja.md)

## Requirements

- C++20 (GCC 13 or later, Clang 18 or later)
- CMake 3.16 or later (3.18 or later when using FetchContent)

## Installation

### FetchContent

Pull it in from your project's CMakeLists.txt. No system install needed, and the version is pinned per project.

```cmake
include(FetchContent)
FetchContent_Declare(kodama
  GIT_REPOSITORY https://github.com/doguto/kodama.git
  GIT_TAG v0.2.0
  SOURCE_SUBDIR kodama)
set(KODAMA_BUILD_TESTS OFF)
FetchContent_MakeAvailable(kodama)

target_link_libraries(app PRIVATE kodama::kodama)
```

### Install script

Builds and installs into `~/.local`. Change the destination with `PREFIX` and the version with `KODAMA_VERSION`.

```sh
curl -fsSL https://raw.githubusercontent.com/doguto/kodama/main/install.sh | sh
```

```cmake
find_package(kodama 0.1 REQUIRED)
target_link_libraries(app PRIVATE kodama::kodama)
```

If `find_package` cannot find it, add `-DCMAKE_PREFIX_PATH=$HOME/.local`.

### colcon

Place it in `src/` of a ROS 2 workspace and build. No ROS dependency.

```sh
colcon build --packages-select kodama
```

## Minimal example

A tree with one Action that moves forward.

```xml
<!-- trees.xml -->
<Kodama>
  <Tree id="Main">
    <Sequence>
      <Forward distance="1.5"/>
      <Sleep milliseconds="500"/>
    </Sequence>
  </Tree>
</Kodama>
```

```cpp
#include <kodama/kodama.hpp>

#include <fstream>
#include <sstream>

using namespace kodama;

struct Forward : Action {
  In<double> distance{this, "distance"};
  double moved = 0;

  void on_start() override { moved = 0; }

  Status on_tick() override {
    moved += 0.1;
    return moved < *distance ? Status::Running : Status::Success;
  }
};

int main() {
  TreeBuilder builder;
  builder.register_node<Forward>("Forward");

  std::ifstream file("trees.xml");
  std::stringstream text;
  text << file.rdbuf();
  const std::string content = text.str();

  auto tree = builder.build({{content, "trees.xml"}}, "Main");
  while (tree->tick() == Status::Running) tree->sleep(std::chrono::milliseconds(10));
}
```

- `build` checks the definition files, creates the nodes and connects the ports. Throws `kodama::Error` on errors
- Call `tick()` periodically to run the tree. Returns `Success` or `Failure` when it finishes

To check definition files at build time: [checking.md](checking.md). A complete working example: [`example/`](../example/).
