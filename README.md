# kodama

ロボット向けの高速な Behavior Tree ライブラリ。BehaviorTree.CPP の設計を見直し、1tick あたりのコストを数十分の一にすることを目指す。

## 特徴

- ツリーを配列に平らに並べ、制御ノードは switch 1つで実行する（仮想関数・ノードごとの mutex・時刻取得なし）
- ポートは生成時に解決する。`In<T>` は値へのポインタを持つだけで、リテラルは生成時に1回だけ変換する。型の不一致は生成時にエラーになる
- Reactive 系ノードは、Blackboard への書き込みで「要再評価」の印が付いたときだけ、先頭の純粋な条件を評価し直す
- 実行中（Running）の経路を記録して、次の tick はその先端から再開する。長く続くアクションのコストが、ツリーの深さに関係なくなる
- 時刻は tick 中に必要になったときだけ1回取る。`Timeout`・`Delay` はスレッドを使わない
- tick は1スレッドで回す。他のスレッドからは `post()` と `wake()` で伝える
- コアはヘッダ1本で、ROS に依存しない（C++20）

## BehaviorTree.CPP との比較

![Tick latency on a typical robot tree](bench/results/tick_latency.svg)

典型的なロボットのツリー（67ノード、Reactive 条件30個、センサ値が10 tick に1回変わる）を20万 tick 回したときの1 tick あたりの時間。クラウド VM（2 vCPU）で、同じバイナリ内で両方を計測した。ほかのケースのグラフは [`bench/README.md`](bench/README.md)、数値は [`bench/results/latest.csv`](bench/results/latest.csv)。

## ビルド

```bash
# CMake 単体
cmake -S kodama -B build && cmake --build build && ctest --test-dir build

# colcon（ROS 2 Jazzy ワークスペース内）
colcon build --packages-select kodama
```

## ベンチマーク

`bench/` に BehaviorTree.CPP との比較ベンチがある（`behaviortree_cpp` が必要）。

```bash
cmake -S bench -B build-bench && cmake --build build-bench
./build-bench/bench_compare > bench/results/latest.csv
python3 bench/plot.py bench/results/latest.csv bench/results
```

## 使い方

```cpp
#include <kodama/kodama.hpp>
using namespace kodama;

struct IsTargetVisible : Leaf {
  In<bool> visible;
  IsTargetVisible(Binder& b) : visible(b.in<bool>("visible")) { b.set_pure(); }
  Status tick(Ctx&) override { return *visible ? Status::Success : Status::Failure; }
};

struct Approach : Leaf {
  In<double> speed;
  Approach(Binder& b) : speed(b.in<double>("speed", 0.5)) {}
  Status tick(Ctx&) override { /* 指令を出す */ return Status::Running; }
  void halt() override { /* 停止 */ }
};

int main() {
  Registry reg;
  reg.add<IsTargetVisible>("IsTargetVisible");
  reg.add<Approach>("Approach");

  // 1. ツリーの定義を組み立てる（構造の検査と解析はここで終わる）
  TreeBuilder b;
  b.begin(Kind::ReactiveSequence);
    b.leaf("IsTargetVisible", {{"visible", "{target_visible}"}});
    b.begin(Kind::Timeout, 3000);
      b.leaf("Approach", {{"speed", "0.8"}});
    b.end();
  b.end();
  auto def = b.build();

  // 2. 定義から実行インスタンスを作る（葉の生成とポートの解決はここで終わる）
  auto bb = std::make_shared<Blackboard>();
  bb->set("target_visible", false);
  Tree tree(def, reg, bb);

  // センサのコールバック（別スレッド）から
  //   tree.post([](Blackboard& bb) { bb.set("target_visible", true); });
  //   tree.wake();

  while (true) {
    tree.tick();
    tree.sleep(std::chrono::milliseconds(10));  // wake() で即座に起きる
  }
}
```

1つの `TreeDef` から、別々の Blackboard を持つ `Tree` を何個でも作れる。

## ツリー定義ファイル

ツリーは XML で書ける。1ファイルに複数のツリーを置き、`SubTree` で名前で呼ぶ。

```xml
<kodama main="Main">
  <Tree id="Main">
    <ReactiveSequence>
      <IsTargetVisible visible="{target_visible}"/>
      <SubTree id="Approach" speed="0.8"/>
    </ReactiveSequence>
  </Tree>
  <Tree id="Approach">
    <Timeout msec="3000">
      <Approach speed="{speed}"/>
    </Timeout>
  </Tree>
</kodama>
```

- 要素名は制御ノード（`Sequence`・`Timeout msec`・`Repeat num_cycles`・`Retry num_attempts`・`Parallel success_count failure_count` など）か、`Registry` に登録した葉の種別名。属性は葉のポートになる。`name` はノード名
- `SubTree` は構築時に展開するので、実行時のコストはない。属性は引数で、`{key}` は呼び出し側のキーにつなぎ、それ以外はリテラルとして渡す。引数にないキーは呼び出しごとの非公開キー（`Approach#1/key`）になる。`_autoremap="true"` で呼び出し側と共有、`{@key}` で根のキーを直接指す
- エラーは `trees.xml:12:7: <Timeout> requires 'msec'` のように位置付き

CMake では1行で組み込む。

```cmake
find_package(kodama REQUIRED)
add_executable(robot main.cpp)
kodama_add_trees(robot FILE trees.xml)   # kodama_trees.hpp を生成
```

```cpp
#include <kodama_trees.hpp>

auto tree = kodama_trees::make(kodama_trees::main_id(), reg, bb);  // kodama::HotTree
while (true) { tree.tick(); tree.tree().sleep(10ms); }
```

| | 本番ビルド（既定） | 開発ビルド（`-DKODAMA_DEV_BUILD=ON`） |
| --- | --- | --- |
| XML | ビルド時に読み、`TreeDef`（解析結果まで）を C++ として埋め込む | 実行時に読む |
| 実行時の読み込み・解析 | なし | 起動時と更新時 |
| ホットリロード | なし | ファイルの更新を検知し、実行中のノードを halt して作り直す。Blackboard は引き継ぐ。読み込みに失敗したら古いツリーで動き続け、`last_error()` に残す |
| 定義の誤り | ビルドで失敗 | ビルドで失敗（構文と構造の検査はどちらでも行う） |

ロボット側のコードはどちらでも同じ。C++ から直接読むなら `TreeFile::load("trees.xml").get("Main")`。

## ディレクトリ構成

```
kodama/                 コア（ROS 非依存）
  include/kodama/
    core/               Status・Error、文字列から値への変換
    blackboard/         スロット、Blackboard、ポート（In / Out）
    node/               葉ノードの API（Leaf・Ctx・Binder・Registry）
    tree/               ツリーの定義（TreeDef）、TreeBuilder、構築時の解析、定義ファイル（TreeFile）、コード生成
    xml/                定義ファイル用の小さな XML パーサ
    runtime/            実行（Executor・Strand）、キャッシュ、Reactive の印、post / wake
    trace/              Tracer
    tree.hpp            Tree（定義から作る実行インスタンス）
    hot_tree.hpp        HotTree（定義ファイルの更新で Tree を作り直す）
    kodama.hpp          全部まとめて読むためのヘッダ
  src/                  上の実装
  tools/                kodama_codegen（定義ファイル → C++）
  cmake/                kodama_add_trees()
  test/                 モジュールごとのテストと、参照実装との差分テスト
bench/                  BehaviorTree.CPP との比較ベンチ
docs/                   設計メモ
```

## ロードマップ

- [x] ツリー定義ファイル（開発ビルド：実行時に読み込み・ホットリロード）
- [x] 定義ファイルから C++ を生成（本番ビルド）
- [x] SubTree
- [ ] `Switch`・`IfThenElse`・`WhileDoElse`
- [ ] ROS 2 連携パッケージ（`kodama_ros`：アクション・サービス・トピック用ノード）
- [ ] 可視化（`Tracer` → Web UI）
- [ ] 1kHz ループでのジッタ計測
- [ ] 初めて入る部分の再帰に、深さの上限チェックを入れる
