# kodama(木魂)

**ロボット制御向け 行動決定木 ライブラリ**

![Tick latency on a delivery robot tree](bench/results/tick_latency.svg)

配達ロボットのツリーの tick 時間（p50）で、BehaviorTree.CPP の **約50倍**、BrainTree の約1.8倍の速さ.

詳細: [bench/README_ja.md](bench/README_ja.md)

## コンセプト

- tick 毎の mutex や timer 等のオーバーヘッド最小化
- 多重関数呼び出しを避けるスタック的データ構造
- 初期化時の静的解析によるエラー検出
- 初期化時の最適化による高速化


## 要件

- C++20（GCC 13 以降, Clang 18 以降）
- CMake 3.16 以降
- ROS 非依存. colcon でのビルドにも対応

## ビルド

```bash
# CMake 単体
cmake -S kodama -B build && cmake --build build && ctest --test-dir build

# colcon（ROS 2 Jazzy ワークスペース内）
colcon build --packages-select kodama
```

## Install

```bash
# curl: ~/.local にビルドして入れる (入れ先は PREFIX、バージョンは KODAMA_VERSION で変更)
curl -fsSL https://raw.githubusercontent.com/doguto/kodama/main/install.sh | sh

# CMake: このリポジトリを clone して入れる
cmake -S kodama -B build -DKODAMA_BUILD_TESTS=OFF && cmake --build build && cmake --install build
```

```cmake
find_package(kodama 0.1 REQUIRED)
target_link_libraries(app PRIVATE kodama::kodama)

# ビルド時に定義ファイルを検査. 誤りがあれば app のビルドが失敗
kodama_check_trees(app FILES trees.xml)
```

`find_package` が見つけられなければ `-DCMAKE_PREFIX_PATH=$HOME/.local` を付ける.

## ベンチマーク

`bench/` に BehaviorTree.CPP・bt.cc・BrainTree・beehive・py_trees との比較ベンチが存在（`behaviortree_cpp` が必要）

```bash
# bt.cc・BrainTree・beehive は CMake が取得. py_trees は pip で別途
cmake -S bench -B build-bench && cmake --build build-bench
./build-bench/bench_compare > compare.csv
python3 bench/python/py_trees_benchmark.py > py_trees.csv
python3 bench/plot.py bench/results compare.csv py_trees.csv
```

## 使い方

```cpp
#include <kodama/kodama.hpp>
using namespace kodama;

struct IsTargetVisible : Condition {
  In<bool> visible{this, "visible"};
  bool evaluate() override { return *visible; }
};

struct Approach : Action {
  In<double> speed{this, "speed", 0.5};  // 省略したら 0.5
  void on_start() override { /* 入ったときに1回: 目標を決める */ }
  Status on_tick() override { /* 指令を出す */ return Status::Running; }
  void on_halt() override { /* 停止 */ }
};

// すぐ終わる葉. Running にならないので、1 tick の中で他の葉と続けて実行される
struct SetGoal : SyncAction {
  Out<double> goal{this, "goal"};
  NodeResult tick() override { goal.set(1.0); return done(Status::Success); }
};

int main() {
  TreeBuilder builder;
  builder.register_condition<IsTargetVisible>("IsTargetVisible");
  builder.register_node<Approach>("Approach");
  builder.register_node<SetGoal>("SetGoal");

  // 定義ファイルの検査・葉の生成・ポートの解決は、ここですべて終わる
  auto blackboard = std::make_shared<Blackboard>();
  blackboard->set("target_visible", false);
  // text は trees.xml の中身。ファイルの読み込みはアプリ側で行う。"trees.xml" はエラーメッセージに出す名前
  auto tree = builder.build({{text, "trees.xml"}}, "Main", blackboard);

  // センサのコールバック（別スレッド）から
  //   tree->post<bool>("target_visible", true);
  //   tree->wake();

  // 根は build で用意され、最初の tick で入る。終わったツリーは止まったままなので、やり直すときは initialize() する
  while (true) {
    if (tree->tick() != Status::Running) tree->initialize();
    tree->sleep(std::chrono::milliseconds(10));  // wake() で即座に起きる
  }
}
```

具体例は [example/](example/).

### ツリー定義ファイル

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

定義ファイルから以下のようにして Tree を構築し、実行する.

```cpp
auto next = builder.build({{text, "trees.xml"}}, "Main", blackboard);  // 失敗したら例外。古い方はそのまま
tree->halt();
tree = std::move(next);  // Blackboard は同じものを渡したので引き継がれる
```

ツリーはファイルに分けて書ける. 渡したファイルは 1 つの集まりとして扱い、SubTree はファイルをまたいで参照可能. ツリーの id は全ファイルで一意.

```cpp
auto tree = builder.build({{main_text, "main.xml"}, {approach_text, "approach.xml"}}, "Main", blackboard);
```

```cmake
kodama_check_trees(app FILES main.xml approach.xml)  # 一緒に build するファイルをまとめて検査
```

### スクリプト

条件と代入を小さな式言語で書ける。

```xml
<Kodama>
  <Tree id="Main">
     <!-- 外部から操作するなど、型を推論できない変数を宣言する -->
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

## ドキュメント

使い方は [guide/](guide/README_ja.md).

設計と内部構造は [docs/](docs/README_ja.md).

## ライセンス

[MIT](LICENSE)
