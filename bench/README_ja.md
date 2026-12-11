# ベンチマーク

[English](README.md) | 日本語

Kodama と他の BT ライブラリの比較ベンチマーク

同一バイナリ内で同じ動作のツリーを各ライブラリで実行し、1 tick あたりの時間を比較. 葉の処理は最小限とし、ライブラリ自体のコストを計測. 数値は [`results/latest.csv`](results/latest.csv).

| ライブラリ | 版 | ツリーの組み立て |
| --- | --- | --- |
| kodama | このリポジトリ | `trees/kodama/` の XML |
| [BehaviorTree.CPP](https://github.com/BehaviorTree/BehaviorTree.CPP) | 4.11.1 | `trees/btcpp/` の XML |
| [bt.cc](https://github.com/hit9/bt.cc) | v0.4.5（`2355947`） | コード（[`src/engines/bt_cc/`](src/engines/bt_cc/)） |
| [BrainTree](https://github.com/arvidsson/BrainTree) | `ff3bc1f` | コード（[`src/engines/brain_tree/`](src/engines/brain_tree/)） |
| [beehive](https://github.com/cbush/beehive) | `b85c156` | コード（[`src/engines/beehive/`](src/engines/beehive/)） |
| [py_trees](https://github.com/splintered-reality/py_trees) | 2.6.0（Python 3.13） | コード（[`python/py_trees_benchmark.py`](python/py_trees_benchmark.py)） |

## 計測環境

OS: Ubuntu 24.04.5 LTS（クラウドの VM）
CPU: Intel Xeon 2.30GHz（4 vCPU）
コンパイラ: GCC 13.3（Release）

1 vCPU に固定し 10回実行した中での中央値（`subtree` のみ別の10回）. ケース毎の四分位範囲は中央値の 10% 程度（配達ロボットの p50 は 4〜9%、bt.cc のみ 27%）.

## 計測ケース

| 種類 | ツリー | 計測対象 |
| --- | --- | --- |
| [単一処理系](#単一処理系) | `trees/*/operations/` | 操作を1つに絞った小さなツリーの 1 tick 時間 |
| [シナリオ系](#シナリオ系) | `trees/*/scenarios/` | ロボットのツリーを20万 tick 実行した際の tick 時間分布 |

ライブラリの機能で書けないケースは、図に「not available」と表示（[ライブラリ毎の違い](#ライブラリ毎の違い)）.

### 単一処理系

#### 葉1個

`operations/leaf.xml`

葉（`Noop`）1個だけのツリーの 1 tick. tick 1回にかかる最小のコスト.

![leaf](results/charts/leaf.svg)

#### 横に並べる

`operations/wide.xml`

| id | 内容 |
| --- | --- |
| `Sequence<N>` | Sequence の下に Noop を N 個（深さ 1） |

Sequence が最後まで終わるまで（1周）の時間. kodama は 1 tick に Action を1つしか進めないため1周に N tick、他のライブラリは 1 tick.

N=1024 の1周は kodama 7.0 μs（1 tick あたり約 6.8 ns）. 1 tick に N 個を進める BrainTree（2.2 μs）・beehive（3.8 μs）の方が速い. BT.CPP は 155 μs.

![wide sequence](results/charts/wide_sequence.svg)

#### 深さ

`operations/depth.xml`

| id | 内容 | kodama | 他のライブラリ |
| --- | --- | --- | --- |
| `Sequence<N>` | Sequence を N 段入れ子にし、先端の葉が Running を返し続ける | `Sequence` | Sequence（Running の子から再開） |
| `Check<N>` | N 段の各段で条件を毎 tick 確認し、先端の葉が Running を返し続ける | 各段が `While` | 各段が Reactive な Sequence（最初の子が条件） |

1 tick の時間. 最適化ではなく実行方式（ストランド）の効果を見るため、kodama は最適化を切って計測（最適化ありでは単一子の Sequence が畳まれ、`Sequence<N>` は葉1個になる）. BT.CPP は XML の入れ子を 256 段までしか読めないため、深さは 200 まで.

- `Sequence<N>`: kodama は実行中経路の先端から再開するため、深さによらず 4〜5 ns で一定. 他のライブラリは毎 tick 根から Running の子をたどり直すため深さに比例（深さ 200 で BrainTree 762 ns、BT.CPP 19.9 μs）
- `Check<N>`: 毎 tick 全段の条件を評価するため kodama も深さに比例（1段あたり約 4.3 ns、深さ 200 で 859 ns）. 深さ 200 で BrainTree 3.1 μs、bt.cc 8.1 μs、BT.CPP 63 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | 内容 |
| --- | --- |
| `Sequence<N>` | Sequence の下に Script（`x += 1`）を N 個 |

1 tick の時間（どのライブラリも 1 tick で Sequence が終わる）. ビルド時の最適化の効果を見るため、kodama は最適化あり・なしの両方を計測. 最適化ありでは隣り合う Script を1つにまとめる（[`docs/optimization_ja.md`](../docs/optimization_ja.md)）. BT.CPP は `Script` ノード. bt.cc・BrainTree・beehive・py_trees にはスクリプトがないため、同じ処理を C++・Python の葉（`Increment`）で記述（スクリプトの解釈がない分、これらに有利）.

N=256 で kodama は最適化あり 695 ns、なし 1.9 μs（2.7倍）. C++ の葉の beehive（886 ns）より速い. BT.CPP は Script 1個につき1回メモリを確保し 101 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | 内容 |
| --- | --- |
| `Nest<N>` | SubTree を N 段入れ子にし、各段でキー `x` を引数で渡す. 先端の葉（`Observe`）は `x` を読みながら Running を返し続ける |

1 tick の時間. kodama は最適化あり・なしの両方を計測. kodama は SubTree を構築時に展開し、キーもスロットに解決する（最適化の有無によらない）. BT.CPP は SubTree ごとにノードとブラックボードを持ち、引数はリマップで親のブラックボードにつなぐ. bt.cc（`Subtree`）・beehive（`tree()`）のツリーは引数を取らないため、`x` はコードで直接渡す. BrainTree・py_trees には SubTree の仕組みがないため対象外.

kodama は最適化の有無によらず、深さによらず 7〜8 ns で一定. 他のライブラリは深さに比例し、深さ 200 で beehive 564 ns、bt.cc 3.8 μs、BT.CPP 46.9 μs（1段あたり約 230 ns. リマップされたキーの読み込みで親のブラックボードをたどるため）.

![subtree nest](results/charts/subtree_nest.svg)

### シナリオ系

#### 配達ロボット

`scenarios/delivery.xml`

[`example/trees/delivery.xml`](../example/trees/delivery.xml) と同じ構成のツリー. コンベアで荷物を拾って棚へ運搬し、電池が減ると作業を中断して充電. SubTree（引数リマップ）・`Timeout`・`Retry`・`Script`・出力ポートを使用し、毎 tick 確認する条件は電池のみ. kodama の `While` は BT.CPP では `ReactiveSequence` + `Inverter`、`If` は `_skipIf` で記述.

- `MoveTo` は `ticks` tick で完了（コンベア・棚へ40 tick、充電場所へ30 tick）
- センサ更新は10 tick 毎. 電池は1減少（充電中は3増加）. 荷物は120 tick 毎にコンベアに到着し、掴むと消える
- `Grasp` は1回おきに失敗し、`Retry` で再試行
- 電池が30未満で作業を中断し、90まで充電. 荷物を保持したまま中断した場合は拾い直さず運搬

![delivery](results/charts/delivery.svg)

20万 tick 中の配達数は BT.CPP・bt.cc・BrainTree・py_trees で 1191 個、kodama で 1363 個. kodama は 1 tick に Action を1つしか進めないため、Action の切り替え毎に他より 1 tick 遅れ、充電サイクルと荷物の到着時刻の関係が変わる. 配達1個あたりの時間（平均 tick 時間 × 20万 ÷ 配達数）は BT.CPP 237 μs、kodama 5.9 μs で 41倍となり、1 tick あたりの比較（平均で 35倍）と同程度.

#### 条件30個の Reactive なツリー

`scenarios/robot.xml`

毎 tick 評価する条件ノードが多いツリーのストレステスト. BT.CPP は66ノード（Reactive な条件30個、30ステップの作業、待機）、kodama は同じ動作を `While` と式中の条件で書いた38ノード. 20万 tick 実行時の tick 時間のパーセンタイル. 1 tick のコストの大半は条件20個の評価.

- 作業の各ステップは10 tick で完了し、30ステップ後に最初から再開
- センサ値（`c*`）は10 tick 毎に変化
- 1000 tick 毎に緊急停止（`e*`）が50 tick 間立ち、作業を中断. 解除後は最初からやり直し

![robot](results/charts/robot.svg)

#### 独自ロボコン5種

`contests/generate.py` が書き出すツリー（`trees/kodama/contests/`・`trees/btcpp/contests/`）と仕様（`trees/spec/contests/`）

架空のロボコンのルールを5つ考え、それぞれに合わせたツリーを1つずつ作成. 小規模から特大まで、実際のロボットのツリーに近い形での速さを比較. 結果の表・グラフは載せず、`bench_compare shooter relay treasure factory team` で計測（グループ名を渡すとそのグループだけを計測）.

| ルール | ノード数 | 内容 |
| --- | ---: | --- |
| ① 玉入れシューター `shooter` | 11 | 装填を待ち、点灯中の的を選んで狙い、撃つ. 一時停止の間は止まる |
| ② ライントレース・リレー `relay` | 52 | 12 か所を順に回り、各地点で次の地点の計算・移動・バトンの読み取り・記録. 障害物の間は止まり、制限時間を過ぎたら走らない |
| ③ 宝探し `treasure` | 121 | 16 マスを順に調べ（失敗したら3回まで再試行）、宝のマスで掘って持ち帰る. 電池が 30 を切ったら中断して充電 |
| ④ 工場ライン `factory` | 291 | 5 本のラインそれぞれで、コンベア・色の仕分け（4色. 満杯の箱は交換）・検査を同時に動かす |
| ⑤ 総合チーム戦 `team` | 906 | 自動フェーズ・回収フェーズ（64 ゾーン、各ゾーンは SubTree）・終盤の駐車. 一時停止と 30 項目の故障を毎 tick 見張り、電池が減ったら充電 |

- 部品は `Sequence`・`Fallback`・`ParallelAll`・毎 tick 確かめる条件（kodama は `While`、BT.CPP は `ReactiveSequence`）・入るときだけ確かめる条件（`If`）・`Retry`・`Script`・SubTree と、葉 `Work`・`WaitFor`・`Try`・`ChargeTo`・`Compute`
- 環境の変化（障害物・電池の減少・的の点灯など）は仕様の `event` 行に書き、10 tick 毎のセンサ更新で全ライブラリに同じように与える
- XML を読めないライブラリ（bt.cc・BrainTree・beehive・py_trees）は、仕様からツリーをコードで組み立て（`src/common/contest.hpp`・`python/py_trees_benchmark.py`）
- 20万 tick 後の得点を標準エラーに出し、ライブラリ間で同じように動いたかを確認. 得点の違いは以下の動作の違いによる
  - kodama は 1 tick に Action を1つしか進めないため、Action の切り替え毎に他より 1 tick 遅れ、得点が少ない. 1 tick あたりの時間を比べるときは、進んだ仕事の量が違うことに注意
  - bt.cc・py_trees の `Retry` は次の tick でやり直す（BT.CPP・BrainTree は同じ tick でやり直す）
  - bt.cc・BrainTree は halt がなく、中断を「前の tick に tick されなかったか」で検出するため、④で数点ずれる
  - py_trees の `Parallel` は子が1つ失敗した時点で失敗する（BT.CPP の `ParallelAll` は全部の子が終わるまで待つ）
- beehive は入れ子の合成ノードを途中から再開できないため、Running を返しうる葉が一番外側の Sequence の直下にしかない①②のみ
- `kodama_all_action` は `Compute` を `SyncAction` ではなく `Action` で登録した kodama. 1 tick で終わる葉を `SyncAction` にしたときの 1 tick の重さ（p99・max）と得点の変化を見るためのもの

## ライブラリ毎の違い

- bt.cc の `Sequence`・`Selector` は毎 tick 先頭から評価（BT.CPP の Reactive 相当）. BT.CPP の `Sequence`・`Fallback` に当たるのは `StatefulSequence`・`StatefulSelector`
- BrainTree には Reactive な合成ノード・`Timeout`・`Retry` がないため、葉と同じく自作（`src/engines/brain_tree/nodes/`）
- bt.cc・BrainTree・beehive には halt がなく、中断されたノードは途中の状態のまま残る. 前の tick に tick されなかったノードは最初からやり直す処理を、自作の葉と、状態を持つライブラリのノード（`RestartAfterInterruption`）に追加
- beehive は再開位置を一番外側の合成ノードにしか持たず、入れ子の Sequence を途中から再開できない. 配達ロボットは書けないため対象外. 毎 tick 確認する条件は、beehive の README に従い別のツリーに分け、作業のツリーの前に毎 tick 実行（`Check<N>` は再開位置を持たせず、毎 tick 根から評価）. 合成ノードは `std::function` で、tick 毎に合成ノード1個につき1回メモリ確保
- py_trees は Python. 計測方法は C++ 側と同じ

## ツリーの定義

kodama 用（`trees/kodama/`）と BT.CPP 用（`trees/btcpp/`）は、同じ id のツリーが同じ動作. kodama は条件を `If`・`While` の式中で呼ぶため、条件を使うツリー（`depth` の `Check<N>`・`robot`）は構造が異なる. BT.CPP の XML には変数宣言がないため、初期値は kodama 側の `<Variable>` から BT.CPP のブラックボードへ設定. 他のライブラリは同じ動作のツリーをコードで組み立て.

CSV の `group` はファイル名、`label` はツリー id からサイズを除いたもの、`n` はサイズ（サイズのないケースは 0）. グラフはサイズのあるケースが `charts/<group>_<label>.svg`、ないケースが `charts/<group>.svg`.

葉ノードは各ライブラリに同名で用意（1ファイル1ノード、`src/engines/*/nodes/`）. kodama では条件（`IsPositive`・`IsBatteryLow`）を `Condition` として登録.

| ノード | 動作 |
| --- | --- |
| `Noop` | 常に Success |
| `Running` | 常に Running |
| `Counter` | 入ってから `limit` 回目の tick で Success、それまで Running |
| `IsPositive` | 入力 `x` > 0 で Success（kodama では真） |
| `IsBatteryLow` | 入力 `battery` < `threshold` で Success（kodama では真） |
| `MoveTo` | 入ったときに `goal` を読み、`ticks` 回目の tick で Success、それまで Running |
| `WaitForItem` | 入力 `visible` > 0 で Success、それまで Running |
| `Grasp` | 1回おきに Failure. 成功時は出力 `holding` に 1 |
| `Observe` | 入力 `value` を毎 tick 読み、Running を返し続ける |
| `Increment` | `x` に 1 を足して Success（kodama・BT.CPP の Script `x += 1` に当たる. スクリプトのないライブラリのみ） |
| `Charge` | 入力 `battery` が `target` に達するまで Running、出力 `charging` に 1. 終了時と halt で 0 |

## 計測とグラフの作り直し

`behaviortree_cpp` が必要. bt.cc・BrainTree・beehive は CMake がコミットを固定して取得. `results/latest.csv` は以下の状態で `bench_compare` と `py_trees_benchmark.py` を10回ずつ交互に実行し、ケース毎の中央値を取ったもの.

- `taskset -c 2` で 1 vCPU に固定
- 他の重い処理は動かさない

```bash
cmake -S bench -B build-bench && cmake --build build-bench
taskset -c 2 ./build-bench/bench_compare > compare.csv
pip install py_trees==2.6.0
taskset -c 2 python3 bench/python/py_trees_benchmark.py > py_trees.csv
python3 bench/plot.py bench/results compare.csv py_trees.csv   # latest.csv・charts/・tick_latency.svg（トップの README 用）. 複数回分の CSV を渡すと中央値
```

`results/2026-12-02_engine_comparison.csv` は kodama の実行方式（再帰 / SuperNode / ストランド / 混合）選定時の比較記録. 詳細は [`docs/design_ja.md`](../docs/design_ja.md) の「実行方式の比較」.
