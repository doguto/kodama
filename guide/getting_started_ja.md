# はじめに

[English](getting_started.md) | 日本語

## 必要なもの

- C++20（GCC 13 以降, Clang 18 以降）
- CMake 3.16 以降（FetchContent で取り込む場合は 3.18 以降）

## インストール

### FetchContent

プロジェクトの CMakeLists.txt から取り込む. システムに入れずに済み、バージョンもプロジェクトごとに固定.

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

### インストールスクリプト

`~/.local` にビルドして入れる. 入れ先は `PREFIX`、バージョンは `KODAMA_VERSION` で変更.

```sh
curl -fsSL https://raw.githubusercontent.com/doguto/kodama/main/install.sh | sh
```

```cmake
find_package(kodama 0.2 REQUIRED)
target_link_libraries(app PRIVATE kodama::kodama)
```

`find_package` が見つけられなければ `-DCMAKE_PREFIX_PATH=$HOME/.local` を付ける.

### colcon

ROS 2 のワークスペースの `src/` に置いてビルド. ROS には依存しない.

```sh
colcon build --packages-select kodama
```

## 最小の例

前に進む Action を1つ持つツリー.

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

- `build` で定義ファイルの検査・ノードの生成・ポートの接続まで完了. 誤りがあれば `kodama::Error` を投げる
- `tick()` を周期的に呼んで実行. 終わると `Success` か `Failure` を返す

定義ファイルをビルド時に検査するには [checking_ja.md](checking_ja.md). 一通り動く例は [`example/`](../example/).
