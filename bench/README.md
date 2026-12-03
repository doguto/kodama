# ベンチマーク

kodama と BehaviorTree.CPP 4.11.1 を、同じマシン・同じバイナリの中で同じツリーを使って比べた結果。数値は 1 tick あたりの時間（`bench/results/latest.csv`）。クラウド VM（2 vCPU）で計測しているので、実行ごとに 10〜20% ほどぶれる。

各グラフは、ケースごとに縦軸を分けている。差の大きさは、棒の高さではなく、上の「× faster」と数値で比べてほしい。

## 典型的なロボットのツリー

66ノード（Reactive の条件30個、30ステップの作業、待機）を20万 tick 回したときの、tick 時間のパーセンタイル。作業の各ステップは10 tick で終わり、30ステップ終えると最初からやり直す。センサ値が10 tick に1回変わる。

![tree latency](results/charts/tree_latency.svg)

## Running が続く間の深さ

葉が Running を返し続けるときの、1 tick の時間。kodama は実行中の経路の先端から再開するので、深さに関係なく一定になる。

![depth running](results/charts/depth_running.svg)

## 毎 tick 全部が完了するツリー

### 幅（Sequence の下に葉が N 個）

![width](results/charts/width.svg)

### 深さ（Sequence の入れ子）

![depth](results/charts/depth.svg)

## 条件の並んだツリー（N 個の条件のあとに Running のアクション）

### Sequence

![conditions under Sequence](results/charts/conds_sequence.svg)

### ReactiveSequence、純粋な条件（入力に変化なし）

kodama は、入力が変わっていないガードを丸ごと飛ばす。

![conditions under ReactiveSequence, pure](results/charts/conds_reactive_pure.svg)

### ReactiveSequence、純粋でない条件（毎 tick 評価が必要）

![conditions under ReactiveSequence, impure](results/charts/conds_reactive_impure.svg)

## 単体のノード

![single nodes](results/charts/single_nodes.svg)

## ツリーの定義

比べるツリーは `trees/` に XML で書いてある。kodama 用（`trees/kodama/`）と BT.CPP 用（`trees/btcpp/`）は書式が違うだけで、同じ id のツリーは同じ構造。BT.CPP の XML には変数の宣言がないので、初期値は kodama 側の `<Variable>` を読んで BT.CPP のブラックボードに入れる。

| ファイル | 内容 |
| --- | --- |
| `width.xml` | Sequence の下に Noop を N 個（`Width<N>`） |
| `depth.xml` | Sequence の N 段の入れ子。葉が Noop（`Depth<N>`）と Running（`DepthRunning<N>`） |
| `conditions.xml` | N 個の条件のあとに Running（`Sequence<N>` / `ReactivePure<N>` / `ReactiveImpure<N>`） |
| `single_nodes.xml` | 単体のノード |
| `robot.xml` | 典型的なロボットのツリー |

葉ノードは両エンジンに同じ名前で登録してある（1ファイル1ノードで `src/engines/*/nodes/`）。

| ノード | 動き |
| --- | --- |
| `Noop` | 毎回 Success |
| `Running` | 毎回 Running |
| `Counter` | 入ってから `limit` 回目の tick で Success、それまでは Running |
| `IsPositive` | 入力 `x` > 0 なら Success（kodama では純粋） |
| `IsPositiveImpure` | `IsPositive` と同じだが、kodama では非純粋 |
| `ReadInteger` | 入力 `in` を読んで Success |

## 計測とグラフの作り直し

```bash
cmake -S bench -B build-bench && cmake --build build-bench
./build-bench/bench_compare > bench/results/latest.csv
python3 bench/plot.py bench/results/latest.csv bench/results   # tick_latency.svg（トップの README 用）と charts/（このページ用）
```

`results/2026-12-02_engine_comparison.csv` は、kodama の実行方式を決めるときに4方式（再帰 / SuperNode / ストランド / 混合）を比べた記録。詳しくは [`docs/design.md`](../docs/design.md) の「実行方式の比較」を参照。
