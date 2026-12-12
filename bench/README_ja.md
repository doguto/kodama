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

1 vCPU に固定し 10回実行した中での中央値. ケース毎の四分位範囲は中央値の 8% 程度（p99.9・max を除く. 配達ロボットの p50 は 0〜7%、bt.cc のみ 14%）. max は VM の割り込みで大きくぶれる.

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

N=1024 の1周は kodama 7.4 μs（1 tick あたり約 7.2 ns）. 1 tick に N 個を進める BrainTree（2.2 μs）・beehive（4.1 μs）の方が速い. BT.CPP は 163 μs.

![wide sequence](results/charts/wide_sequence.svg)

#### 深さ

`operations/depth.xml`

| id | 内容 | kodama | 他のライブラリ |
| --- | --- | --- | --- |
| `Sequence<N>` | Sequence を N 段入れ子にし、先端の葉が Running を返し続ける | `Sequence` | Sequence（Running の子から再開） |
| `Check<N>` | N 段の各段で条件を毎 tick 確認し、先端の葉が Running を返し続ける | 各段が `While` | 各段が Reactive な Sequence（最初の子が条件） |

1 tick の時間. 最適化ではなく実行方式（ストランド）の効果を見るため、kodama は最適化を切って計測（最適化ありでは単一子の Sequence が畳まれ、`Sequence<N>` は葉1個になる）. BT.CPP は XML の入れ子を 256 段までしか読めないため、深さは 200 まで.

- `Sequence<N>`: kodama は実行中経路の先端から再開するため、深さによらず約 5 ns で一定. 他のライブラリは毎 tick 根から Running の子をたどり直すため深さに比例（深さ 200 で BrainTree 796 ns、BT.CPP 20.1 μs）
- `Check<N>`: 毎 tick 全段の条件を評価するため kodama も深さに比例（1段あたり約 3.7 ns、深さ 200 で 752 ns）. 深さ 200 で BrainTree 3.3 μs、bt.cc 8.3 μs、BT.CPP 63 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | 内容 |
| --- | --- |
| `Sequence<N>` | Sequence の下に Script（`x += 1`）を N 個 |

1 tick の時間（どのライブラリも 1 tick で Sequence が終わる）. ビルド時の最適化の効果を見るため、kodama は最適化あり・なしの両方を計測. 最適化ありでは隣り合う Script を1つにまとめる（[`docs/optimization_ja.md`](../docs/optimization_ja.md)）. BT.CPP は `Script` ノード. bt.cc・BrainTree・beehive・py_trees にはスクリプトがないため、同じ処理を C++・Python の葉（`Increment`）で記述（スクリプトの解釈がない分、これらに有利）.

N=256 で kodama は最適化あり 564 ns、なし 1.6 μs（2.9倍）. C++ の葉の beehive（913 ns）より速い. BT.CPP は Script 1個につき1回メモリを確保し 102 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | 内容 |
| --- | --- |
| `Nest<N>` | SubTree を N 段入れ子にし、各段でキー `x` を引数で渡す. 先端の葉（`Observe`）は `x` を読みながら Running を返し続ける |

1 tick の時間. kodama は最適化あり・なしの両方を計測. kodama は SubTree を構築時に展開し、キーもスロットに解決する（最適化の有無によらない）. BT.CPP は SubTree ごとにノードとブラックボードを持ち、引数はリマップで親のブラックボードにつなぐ. bt.cc（`Subtree`）・beehive（`tree()`）のツリーは引数を取らないため、`x` はコードで直接渡す. BrainTree・py_trees には SubTree の仕組みがないため対象外.

kodama は最適化の有無によらず、深さによらず 5〜6 ns で一定. 他のライブラリは深さに比例し、深さ 200 で beehive 223 ns、bt.cc 1.7 μs、BT.CPP 26.9 μs（1段あたり約 130 ns. リマップされたキーの読み込みで親のブラックボードをたどるため）.

![subtree nest](results/charts/subtree_nest.svg)

### シナリオ系

ロボットを想定した6種のツリーを20万 tick 実行し、tick 時間の分布（平均・p50・p99・p99.9・最大）を計測. センサの更新は10 tick 毎に tick の前に行い、全ライブラリに同じ変化を与える. 20万 tick 後の成果（配達数・得点）を標準エラーに出し、ライブラリ間で同じように動いたかを確認.

| シナリオ | ツリー | ノード数 | 内容 |
| --- | --- | ---: | --- |
| [配達ロボット](#配達ロボット) | `scenarios/delivery.xml` | 16 | コンベアで荷物を拾って棚へ運ぶ. 電池が減ったら充電 |
| [玉入れシューター](#玉入れシューター) | `scenarios/shooter.xml` | 11 | 装填を待ち、点灯中の的を狙って撃つ |
| [ライントレース・リレー](#ライントレースリレー) | `scenarios/relay.xml` | 52 | 12 か所を順に回り、バトンを読んで記録する |
| [宝探し](#宝探し) | `scenarios/treasure.xml` | 121 | 16 マスを順に調べ、宝を掘って持ち帰る. 電池が減ったら充電 |
| [工場ライン](#工場ライン) | `scenarios/factory.xml` | 291 | 5 本のラインでコンベア・仕分け・検査を同時に動かす |
| [総合チーム戦](#総合チーム戦) | `scenarios/team.xml` | 906 | 自動・回収（64 ゾーン）・駐車. 一時停止と 30 項目の故障を毎 tick 見張る |

- 配達ロボットは [`example/trees/delivery.xml`](../example/trees/delivery.xml) と同じ構成. ほかの5種は架空のロボコンのルールに合わせたツリーで、`scenarios/generate.py` が kodama・BT.CPP の XML と、XML を読めないライブラリ向けの仕様（`trees/spec/scenarios/`. 環境の変化も `event` 行に書く）を書き出す. bt.cc・BrainTree・beehive・py_trees は仕様からツリーを組み立て（`src/common/contest.hpp`・`python/py_trees_benchmark.py`）
- ロボコン5種の葉は `Work`（`ticks` tick で完了. `hold` が 0 でない間は進まない）・`WaitFor`（`flag` が正になるまで待ち、`budget` tick で失敗）・`Try`（`ticks` tick かけて1回おきに失敗）・`ChargeTo`（`level` を 1 tick に 1 ずつ上げる）・`Compute`（`out = (a * 7 + b) % mod`. 1 tick で終わる `SyncAction`）
- `bench_compare` にグループ名を渡すと、そのグループだけを計測（例: `bench_compare shooter team`）
- 成果の違いは以下の動作の違いによる
  - kodama は 1 tick に Action を1つしか進めないため、Action の切り替え毎に他より 1 tick 遅れる. 1 tick あたりの時間を比べるときは、進んだ仕事の量が違うことに注意
  - bt.cc・py_trees の `Retry` は次の tick でやり直す（BT.CPP・BrainTree は同じ tick でやり直す）
  - bt.cc・BrainTree は halt がなく、中断を「前の tick に tick されなかったか」で検出する
  - py_trees の `Parallel` は子が1つ失敗した時点で失敗する（BT.CPP の `ParallelAll` は全部の子が終わるまで待つ）
- ロボコン5種では、`Compute` を `Action` で登録した kodama（`kodama_all_action`）も計測. 1 tick で終わる葉を `SyncAction` にしたときの 1 tick の重さ（p99・max）と得点の変化を見るためのもの. p99 は SyncAction 版の方が重いこともある（工場ライン 467 ns 対 418 ns）が、得点はリレーで 1810 対 1451、総合チーム戦で 5751 対 4566 と高く、1点あたりの時間は総合チーム戦で 2.9 μs 対 3.6 μs と少ない

#### 配達ロボット

`scenarios/delivery.xml`

コンベアで荷物を拾って棚へ運搬し、電池が減ると作業を中断して充電. SubTree（引数リマップ）・`Timeout`・`Retry`・`Script`・出力ポートを使用し、毎 tick 確認する条件は電池のみ. kodama の `While` は BT.CPP では `ReactiveSequence` + `Inverter`、`If` は `_skipIf` で記述.

- `MoveTo` は `ticks` tick で完了（コンベア・棚へ40 tick、充電場所へ30 tick）
- センサ更新は10 tick 毎. 電池は1減少（充電中は3増加）. 荷物は120 tick 毎にコンベアに到着し、掴むと消える
- `Grasp` は1回おきに失敗し、`Retry` で再試行
- 電池が30未満で作業を中断し、90まで充電. 荷物を保持したまま中断した場合は拾い直さず運搬

![delivery](results/charts/delivery.svg)

20万 tick 中の配達数は BT.CPP・bt.cc・BrainTree・py_trees で 1191 個、kodama で 1363 個. kodama は 1 tick に Action を1つしか進めないため、Action の切り替え毎に他より 1 tick 遅れ、充電サイクルと荷物の到着時刻の関係が変わる. 配達1個あたりの時間（平均 tick 時間 × 20万 ÷ 配達数）は BT.CPP 241 μs、kodama 5.9 μs で 41倍となり、1 tick あたりの比較（平均で 36倍）と同程度.

#### 玉入れシューター

`scenarios/shooter.xml`

固定の射出機. 装填された玉を、点灯中の的に撃つ. 一時停止の間は全体を止める（毎 tick 確認）.

- 玉は40 tick 毎に装填される. 200 tick 待っても来なければやり直し
- 的は3つで、点灯する的が500 tick 毎に変わる. 点灯中の的を選び、6 tick 狙って 3 tick で撃つ. 撃ったときに的が点灯したままなら得点
- 一時停止は3000 tick 毎に50 tick 間

![shooter](results/charts/shooter.svg)

p50 は kodama 33 ns、BrainTree 78 ns、BT.CPP 892 ns. 得点は `kodama_all_action` 以外すべて 5000 で、1点あたりの時間（平均 tick 時間 × 20万 ÷ 得点）は kodama 1.4 μs、BT.CPP 41 μs（29倍）.

#### ライントレース・リレー

`scenarios/relay.xml`

12 か所のチェックポイントを順に回り、各地点で次の地点の計算・移動・バトンの読み取り・記録をする. 1周で得点. 制限時間を過ぎたら走らない（毎 tick 確認）.

- 移動は 8 tick. 障害物がある間（230 tick 毎に20 tick 間）は止まる
- バトンの値は10 tick 毎に変わる
- 試合時間は18000 tick で、17000 tick を過ぎたら次の試合まで走らない

![relay](results/charts/relay.svg)

p50 は kodama 33 ns、BrainTree 77 ns、BT.CPP 902 ns. 1点あたりの時間は kodama 4.3 μs、BT.CPP 120 μs（28倍）. 得点は kodama 1810、他は 2047（Action の切り替え毎に 1 tick 遅れるため）.

#### 宝探し

`scenarios/treasure.xml`

16 マスを順に調べ、宝のマスで掘って持ち帰る. 電池が 30 を切ったら中断し（毎 tick 確認）、充電場所へ移動して 90 まで充電.

- マスへの移動は 3〜6 tick. 調べるのは 2 tick で、1回おきに失敗し、`Retry` で3回まで再試行
- 宝のマスは6000 tick 毎に変わる. 宝のマスなら 4 tick 掘り、12 tick で持ち帰って得点
- 電池は10 tick 毎に1減り、充電は 1 tick に 1 増える

![treasure](results/charts/treasure.svg)

p50 は kodama 33 ns、BrainTree 69 ns、BT.CPP 1.4 μs. 1点あたりの時間は kodama 2.8 μs、BT.CPP 93 μs（33倍）.

#### 工場ライン

`scenarios/factory.xml`

5 本のラインそれぞれで、コンベア・色の仕分け・検査を `ParallelAll` で同時に動かす. 仕分けた部品の数が得点.

- コンベア: 4 tick で1つ送る. 詰まっている間（410 tick 毎に20 tick 間）は止まる
- 仕分け: 部品（50 tick 毎に届く）を待ち、色（4色. 30 tick 毎に変わる）に合った箱へアームを動かして入れる. 箱が8個で満杯なら 6 tick かけて交換
- 検査: 検査の合図（90 tick 毎）を待ち、撮影（1回おきに失敗し、`Retry` で3回まで再試行）してから合否を記録

![factory](results/charts/factory.svg)

p50 は kodama 62 ns、BrainTree 139 ns、BT.CPP 2.0 μs. 1点あたりの時間は kodama 1.8 μs、BT.CPP 64 μs（36倍）.

#### 総合チーム戦

`scenarios/team.xml`

1試合18000 tick. 最初の1500 tick は自動フェーズ（16 地点を回る）、16500 tick からは駐車、その間は回収フェーズ. 一時停止と 30 項目の故障を毎 tick 確認し、どれかが立てば全体を止める. 電池が 30 を切ったら回収をやめて充電.

- 回収: 時刻と持っている玉の数から 64 ゾーンのどれかを選び、ゾーンの SubTree を実行. ゾーンへ移動（相手が近い間は止まる）し、玉がなければ補充を待ち（30 tick で諦める）、つかんで（`Retry` で3回まで）離れる
- 玉を3個持ったらゴールへ運び（1回おきに失敗し、`Retry` で2回まで）、持っている数だけ得点. 駐車で5点
- 一時停止は9000 tick 毎に100 tick 間、各故障は30000 tick 毎に20 tick 間. 玉は各ゾーンに400 tick 毎に補充される
- 64 ゾーンの SubTree は、kodama では生成時に展開し、BT.CPP では SubTree ノードとして引数をリマップする

![team](results/charts/team.svg)

p50 は kodama 64 ns、BrainTree 760 ns、BT.CPP 12.7 μs. kodama は 11 ノードのツリーと変わらない 1 tick のコストのまま、BT.CPP はツリーの大きさに比例して増える. 1点あたりの時間は kodama 2.9 μs、BT.CPP 422 μs（145倍）.

## ライブラリ毎の違い

- bt.cc の `Sequence`・`Selector` は毎 tick 先頭から評価（BT.CPP の Reactive 相当）. BT.CPP の `Sequence`・`Fallback` に当たるのは `StatefulSequence`・`StatefulSelector`
- BrainTree には Reactive な合成ノード・`Timeout`・`Retry` がないため、葉と同じく自作（`src/engines/brain_tree/nodes/`）
- bt.cc・BrainTree・beehive には halt がなく、中断されたノードは途中の状態のまま残る. 前の tick に tick されなかったノードは最初からやり直す処理を、自作の葉と、状態を持つライブラリのノード（`RestartAfterInterruption`）に追加
- beehive は再開位置を一番外側の合成ノードにしか持たず、入れ子の Sequence を途中から再開できない. シナリオ系は、Running を返しうる葉が一番外側の Sequence の直下にしかない玉入れシューター・ライントレースリレーのみ. 毎 tick 確認する条件は、beehive の README に従い別のツリーに分け、作業のツリーの前に毎 tick 実行（`Check<N>` は再開位置を持たせず、毎 tick 根から評価）. 合成ノードは `std::function` で、tick 毎に合成ノード1個につき1回メモリ確保
- py_trees は Python. 計測方法は C++ 側と同じ

## ツリーの定義

kodama 用（`trees/kodama/`）と BT.CPP 用（`trees/btcpp/`）は、同じ id のツリーが同じ動作. kodama は条件を `If`・`While` の式中で呼ぶため、条件を使うツリー（`depth` の `Check<N>`）は構造が異なる. BT.CPP の XML には変数宣言がないため、初期値は kodama 側の `<Variable>` から BT.CPP のブラックボードへ設定. 他のライブラリは同じ動作のツリーをコードで組み立て.

CSV の `group` はファイル名、`label` はツリー id からサイズを除いたもの、`n` はサイズ（サイズのないケースは 0）. グラフはサイズのあるケースが `charts/<group>_<label>.svg`、ないケースが `charts/<group>.svg`.

葉ノードは各ライブラリに同名で用意（1ファイル1ノード、`src/engines/*/nodes/`）. kodama では条件（`IsPositive`・`IsBatteryLow`）を `Condition` として登録.

| ノード | 動作 |
| --- | --- |
| `Noop` | 常に Success |
| `Running` | 常に Running |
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
