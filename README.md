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
python3 bench/plot.py bench/results/latest.csv bench/results/tick_latency.svg
python3 bench/plot_all.py bench/results/latest.csv bench/results/charts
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

  Tree tree;
  tree.begin(Kind::ReactiveSequence);
    tree.leaf(reg, "IsTargetVisible", {{"visible", "{target_visible}"}});
    tree.begin(Kind::Timeout, 3000);
      tree.leaf(reg, "Approach", {{"speed", "0.8"}});
    tree.end();
  tree.end();
  tree.finalize();

  // センサのコールバック（別スレッド）から
  //   tree.post([](Blackboard& bb) { bb.set("target_visible", true); });
  //   tree.wake();

  while (true) {
    tree.tick();
    tree.sleep(std::chrono::milliseconds(10));  // wake() で即座に起きる
  }
}
```

## ロードマップ

- [ ] ツリー定義ファイル（開発ビルド：実行時に読み込み・ホットリロード）
- [ ] 定義ファイルから C++ を生成（本番ビルド）
- [ ] SubTree、`Switch`・`IfThenElse`
- [ ] ROS 2 連携パッケージ（`kodama_ros`：アクション・サービス・トピック用ノード）
- [ ] 可視化（`Tracer` → Web UI）
- [ ] 1kHz ループでのジッタ計測
- [ ] 初めて入る部分の再帰に、深さの上限チェックを入れる
