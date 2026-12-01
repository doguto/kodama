# kodama

ROBOSTEP 向けの高速な Behavior Tree ライブラリ。BehaviorTree.CPP の設計を見直し、1tick あたりのコストを数十分の一にすることを目指す。

## 特徴

- ツリーを配列に平らに並べ、制御ノードは switch 1つで実行する（仮想関数・ノードごとの mutex・時刻取得なし）
- ポートは生成時に解決する。`In<T>` は値へのポインタを持つだけで、リテラルは生成時に1回だけ変換する。型の不一致は生成時にエラーになる
- Reactive 系ノードは、Blackboard への書き込みで「要再評価」の印が付いたときだけ、先頭の純粋な条件を評価し直す
- 時刻は tick 中に必要になったときだけ1回取る。`Timeout`・`Delay` はスレッドを使わない
- tick は1スレッドで回す。他のスレッドからは `post()` と `wake()` で伝える
- コアはヘッダ1本で、ROS に依存しない（C++20）

## BehaviorTree.CPP との比較

同じマシン・同じバイナリで計測（クラウド VM、2 vCPU）。生データは [`docs/bench_results_2026-12-01.csv`](docs/bench_results_2026-12-01.csv)。

| ケース | BT.CPP 4.11.1 | kodama |
| --- | --- | --- |
| Noop 1個 | 183 ns | 6 ns |
| Sequence + Noop×1024 | 260 μs | 8.3 μs |
| ReactiveSequence 純粋な条件×256（入力に変化なし） | 76 μs | 11 ns |
| `getInput`（リテラル） | 273 ns・確保1回 | 5 ns・確保0回 |
| `Timeout` | 7.6 μs・確保4回 | 39 ns |
| ロボコン想定のツリー 67ノード（p99） | 27.5 μs | 212 ns |

## ビルド

```bash
# CMake 単体
cmake -S kodama -B build && cmake --build build && ctest --test-dir build

# colcon（ROS 2 Jazzy ワークスペース内）
colcon build --packages-select kodama
```

BehaviorTree.CPP との比較ベンチは `-DKODAMA_BUILD_BENCHMARKS=ON`（`behaviortree_cpp` が必要）。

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
