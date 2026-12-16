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
| [py_trees](https://github.com/splintered-reality/py_trees) | 2.6.0（Python 3.12） | コード（[`python/py_trees_benchmark.py`](python/py_trees_benchmark.py)） |

## 計測環境

OS: Ubuntu 24.04.5 LTS（Windows 11 の WSL2）
CPU: Intel Core i7-13700H（WSL の VM を P コアに固定）
コンパイラ: GCC 15.2（Release）

1 コアに固定し 10回実行した中での中央値. ケース毎の四分位範囲は中央値の 7% 程度（p99・p99.9・max を除く）.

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

Sequence が最後まで終わるまで（1周）の時間. Noop は kodama では `SyncAction`、BT.CPP では `SyncActionNode` なので、どのライブラリも1周 1 tick.

最適化ありの kodama は、続く Noop を1つの `SyncSequence` にまとめ、strand に積まずに順に tick する（[`docs/optimization_ja.md`](../docs/optimization_ja.md)）. N=1024 の1周は kodama 1.5 μs（葉1つあたり約 1.5 ns）、BrainTree 2.0 μs、beehive 3.5 μs、bt.cc 35 μs、BT.CPP 126 μs.

![wide sequence](results/charts/wide_sequence.svg)

#### 深さ

`operations/depth.xml`

| id | 内容 | kodama | 他のライブラリ |
| --- | --- | --- | --- |
| `Sequence<N>` | Sequence を N 段入れ子にし、先端の葉が Running を返し続ける | `Sequence` | Sequence（Running の子から再開） |
| `Check<N>` | N 段の各段で条件を毎 tick 確認し、先端の葉が Running を返し続ける | 各段が `While` | 各段が Reactive な Sequence（最初の子が条件） |

1 tick の時間. 最適化ではなく実行方式（ストランド）の効果を見るため、kodama は最適化を切って計測（最適化ありでは単一子の Sequence が畳まれ、`Sequence<N>` は葉1個になる）. BT.CPP は XML の入れ子を 256 段までしか読めないため、深さは 200 まで.

- `Sequence<N>`: kodama は実行中経路の先端から再開するため、深さによらず約 5 ns で一定. 他のライブラリは毎 tick 根から Running の子をたどり直すため深さに比例（深さ 200 で BrainTree 672 ns、BT.CPP 15.7 μs）
- `Check<N>`: 毎 tick 全段の条件を評価するため kodama も深さに比例（1段あたり約 3.4 ns、深さ 200 で 690 ns）. 深さ 200 で BrainTree 2.9 μs、bt.cc 7.6 μs、BT.CPP 50 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | 内容 |
| --- | --- |
| `Sequence<N>` | Sequence の下に Script（`x += 1`）を N 個 |

1 tick の時間（どのライブラリも 1 tick で Sequence が終わる）. ビルド時の最適化の効果を見るため、kodama は最適化あり・なしの両方を計測. 最適化ありでは隣り合う Script を1つにまとめる（[`docs/optimization_ja.md`](../docs/optimization_ja.md)）. BT.CPP は `Script` ノード. bt.cc・BrainTree・beehive・py_trees にはスクリプトがないため、同じ処理を C++・Python の葉（`Increment`）で記述（スクリプトの解釈がない分、これらに有利）.

N=256 で kodama は最適化あり 504 ns、なし 1.5 μs（3.0倍）. C++ の葉の beehive（761 ns）より速い. BT.CPP は Script 1個につき1回メモリを確保し 86 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | 内容 |
| --- | --- |
| `Nest<N>` | SubTree を N 段入れ子にし、各段でキー `x` を引数で渡す. 先端の葉（`Observe`）は `x` を読みながら Running を返し続ける |

1 tick の時間. kodama は最適化あり・なしの両方を計測. kodama は SubTree を構築時に展開し、キーもスロットに解決する（最適化の有無によらない）. BT.CPP は SubTree ごとにノードとブラックボードを持ち、引数はリマップで親のブラックボードにつなぐ. bt.cc（`Subtree`）・beehive（`tree()`）のツリーは引数を取らないため、`x` はコードで直接渡す. BrainTree・py_trees には SubTree の仕組みがないため対象外.

kodama は最適化の有無によらず、深さによらず約 5 ns で一定. 他のライブラリは深さに比例し、深さ 200 で beehive 196 ns、bt.cc 1.6 μs、BT.CPP 21.1 μs（1段あたり約 105 ns. リマップされたキーの読み込みで親のブラックボードをたどるため）.

![subtree nest](results/charts/subtree_nest.svg)

### シナリオ系

ロボットを想定した6種のツリーを20万 tick 実行し、tick 時間の分布（平均・p50・p99・p99.9・最大）を計測.

| シナリオ | ツリー | ノード数 | 内容 |
| --- | --- | ---: | --- |
| [配達ロボット](#配達ロボット) | `scenarios/delivery.xml` | 15 | コンベアで荷物を拾って棚へ運ぶ. 電池が減ったら充電 |
| [玉入れシューター](#玉入れシューター) | `scenarios/shooter.xml` | 6 | 装填を待ち、光っている的を狙って撃つ |
| [ライントレース配送](#ライントレース配送) | `scenarios/relay.xml` | 17 | スタートでバトンをつかみ、信号のある3つのチェックポイントを通ってゴールへ運ぶ |
| [玉拾い](#玉拾い) | `scenarios/collector.xml` | 42 | 4つのゾーンを回り、玉があればゴールへ運ぶ. 電池が減ったら充電 |
| [色分け](#色分け) | `scenarios/sorter.xml` | 203 | 2つのフィーダーからブロックを受け取り、色で箱に分けて入れる |
| [総合チーム戦](#総合チーム戦) | `scenarios/match.xml` | 72 | 審判の局面に従い、自動ルート・回収と射撃・駐車を行う |

ノード数は kodama の XML で SubTree を展開して数えたもの.

#### 配達ロボット

`scenarios/delivery.xml`. SubTree（引数リマップ）・`Timeout`・`Retry`・`Script`・出力ポートを使用. 毎 tick 確認する条件は電池のみ.

![delivery](results/charts/delivery.svg)

平均 tick 時間は kodama 28.6 ns、BT.CPP 1.4 μs（49倍）.

#### 玉入れシューター

`scenarios/shooter.xml`. 非常停止を毎 tick 確認.

```xml
<While if="!emergency">
  <Sequence>
    <WaitFor signal="{loaded}"/>
    <DetectTarget target="{target}"/>
    <Aim target="{target}"/>
    <Shoot/>
  </Sequence>
</While>
```

![shooter](results/charts/shooter.svg)

p50 は kodama 28 ns、beehive 34 ns、BrainTree 56 ns、bt.cc 223 ns、BT.CPP 942 ns. BT.CPP は 1 tick に1回メモリを確保し、kodama は確保しない.

#### ライントレース配送

`scenarios/relay.xml`. 試合時間を毎 tick 確認.

![relay](results/charts/relay.svg)

p50 は kodama 27 ns、beehive 43 ns、BrainTree 47 ns、bt.cc 418 ns、BT.CPP 1.1 μs. 平均 tick 時間は kodama 31.7 ns、BT.CPP 1.2 μs（38倍）.

#### 玉拾い

`scenarios/collector.xml`. 電池を毎 tick 確認.

![collector](results/charts/collector.svg)

p50 は kodama 29 ns、BrainTree 44 ns、bt.cc 509 ns、BT.CPP 1.3 μs. 平均 tick 時間は kodama 37.1 ns、BT.CPP 1.4 μs（38倍）.

#### 色分け

`scenarios/sorter.xml`. SubTree 18個・`Switch5`・`ParallelAll`・`Fallback` + `If`・入れ子の `While` を使用.

![sorter](results/charts/sorter.svg)

p50 は kodama 34 ns、BrainTree 106 ns、bt.cc 1.8 μs、BT.CPP 2.6 μs. p99.9 は kodama 467 ns、BT.CPP 19 μs で、BT.CPP は 1 tick に 4.5 回メモリを確保する（ブラックボードに書く色の文字列など）. 平均 tick 時間は kodama 60.7 ns、BT.CPP 2.9 μs（48倍）.

#### 総合チーム戦

`scenarios/match.xml`. `Switch3` で審判の局面を選び、非常停止を毎 tick 確認. kodama の `While` は同じ tick のうちに子を繰り返すため、外側の `While` は `loop_count="1"`.

![match](results/charts/match.svg)

p50 は kodama 33 ns、BrainTree 88 ns、bt.cc 677 ns、BT.CPP 2.7 μs. p99.9 は kodama 406 ns、BT.CPP 13 μs で、BT.CPP は 1 tick に 7.2 回メモリを確保する. 平均 tick 時間は kodama 53.9 ns、BT.CPP 2.7 μs（50倍）.

## ライブラリ毎の違い

- bt.cc の `Sequence`・`Selector` は毎 tick 先頭から評価（BT.CPP の Reactive 相当）. BT.CPP の `Sequence`・`Fallback` に当たるのは `StatefulSequence`・`StatefulSelector`
- BrainTree には Reactive な合成ノード・`Timeout`・`Retry` がないため、葉と同じく自作（`src/engines/brain_tree/nodes/`）
- bt.cc・BrainTree・beehive には halt がなく、中断されたノードは途中の状態のまま残る. 前の tick に tick されなかったノードは最初からやり直す処理を、自作の葉と、状態を持つライブラリのノード（`RestartAfterInterruption`）に追加
- beehive は再開位置を一番外側の合成ノードにしか持たず、入れ子の Sequence を途中から再開できない. シナリオ系は、Running を返しうる葉が一番外側の Sequence の直下にしかない玉入れシューター・ライントレースリレーのみ. 毎 tick 確認する条件は、beehive の README に従い別のツリーに分け、作業のツリーの前に毎 tick 実行（`Check<N>` は再開位置を持たせず、毎 tick 根から評価）. 合成ノードは `std::function` で、tick 毎に合成ノード1個につき1回メモリ確保
- py_trees は Python. 計測方法は C++ 側と同じ
