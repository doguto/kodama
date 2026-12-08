# ベンチマーク

[English](README.md) | 日本語

Kodama と BehaviorTree.CPP 4.11.1 の比較ベンチマーク

同一バイナリ内で同じ動作のツリーを両エンジンで実行し、1 tick あたりの時間を比較. 葉の処理は最小限とし、エンジン自体のコストを計測. 数値は [`results/latest.csv`](results/latest.csv).

## 計測環境

OS: Windows 11 Pro 22H2 22621.2215、WSL2 Ubuntu 22.04.3 LTS
CPU: Intel Core i7-13700H（Pコア6、Eコア8、12コア20スレッド）
コンパイラ: GCC 15.2（Release）

CPU を固定し 10回実行した中での中央値.

## 計測ケース

| 種類 | ツリー | 計測対象 |
| --- | --- | --- |
| [単一処理系](#単一処理系) | `trees/*/operations/` | 操作を1つに絞った小さなツリーの 1 tick 時間 |
| [シナリオ系](#シナリオ系) | `trees/*/scenarios/` | ロボットのツリーを20万 tick 実行した際の tick 時間分布 |

### 単一処理系

#### ツリーをたどる

`operations/traverse.xml`

| id | 内容 |
| --- | --- |
| `Leaf` | 葉1個のみ |
| `Wide<N>` | Sequence 下に Noop を N 個. kodama は 1 tick に Action を1つしか tick しないため、1 tick で進むのは Noop 1個（BT.CPP は N 個すべて）. 同一仕事量の比較ではない |
| `Deep<N>` | Sequence を N 段入れ子にし、先端に Noop. kodama では最適化により葉1個に |

![traverse](results/charts/traverse.svg)
![traverse wide](results/charts/traverse_wide.svg)
![traverse deep](results/charts/traverse_deep.svg)

#### Running からの再開

`operations/resume.xml`

| id | 内容 |
| --- | --- |
| `Deep<N>` | Sequence を N 段入れ子にし、先端の葉が Running を返し続ける |

kodama は実行中経路の先端から再開するため、深さによらず一定.

![resume deep](results/charts/resume_deep.svg)

#### 条件の評価

`operations/guard.xml`

N 個の条件の後に Running の Action を配置. kodama では条件を葉にせず、`If`・`While` の式中で `IsPositive(x: x) && ...` と呼ぶ.

| id | BT.CPP | kodama |
| --- | --- | --- |
| `Sequence<N>` | Sequence（入るときのみ評価） | `If` |
| `ReactivePure<N>` | ReactiveSequence、純粋な条件（入力変化なし） | `While`（毎 tick 評価. kodama に純粋な条件の区別はない） |
| `ReactiveImpure<N>` | ReactiveSequence、純粋でない条件（毎 tick 評価が必要） | `While`（`ReactivePure<N>` と同じ木） |

![guard sequence](results/charts/guard_sequence.svg)
![guard reactive pure](results/charts/guard_reactive_pure.svg)
![guard reactive impure](results/charts/guard_reactive_impure.svg)

#### ポートの読み書き

`operations/port.xml`

| id | 内容 |
| --- | --- |
| `ReadBlackboard` | ブラックボードのキー（`{k}`）から読み込み |
| `ReadLiteral` | リテラルから読み込み |
| `Write` | 出力ポートへ書き込み |

![port](results/charts/port.svg)

#### 葉の開始・終了と中断

`operations/lifecycle.xml`

| id | 内容 |
| --- | --- |
| `StartAndSucceed` | 毎 tick 葉に入り、1 tick で Success |
| `Halt` | 条件が1 tick おきに偽となり、Running の作業を毎回中断（BT.CPP は ReactiveSequence、kodama は `While`） |

![lifecycle](results/charts/lifecycle.svg)

#### デコレータ

`operations/decorator.xml`

| id | 内容 |
| --- | --- |
| `TimeoutNoop` | Noop を Timeout で包む |

![decorator](results/charts/decorator.svg)

### シナリオ系

#### 配達ロボット

`scenarios/delivery.xml`

[`example/trees/delivery.xml`](../example/trees/delivery.xml) と同じ構成のツリー. コンベアで荷物を拾って棚へ運搬し、電池が減ると作業を中断して充電. SubTree（引数リマップ）・`Timeout`・`Retry`・`Script`・出力ポートを使用し、毎 tick 確認する条件は電池のみ. kodama の `While` は BT.CPP では `ReactiveSequence` + `Inverter`、`If` は `_skipIf` で記述.

- `MoveTo` は `ticks` tick で完了（コンベア・棚へ40 tick、充電場所へ30 tick）
- センサ更新は10 tick 毎. 電池は1減少（充電中は3増加）. 荷物は120 tick 毎にコンベアに到着し、掴むと消える
- `Grasp` は1回おきに失敗し、`Retry` で再試行
- 電池が30未満で作業を中断し、90まで充電. 荷物を保持したまま中断した場合は拾い直さず運搬

![delivery](results/charts/delivery.svg)

kodama は 1 tick に Action を1つしか進めないため、Action の切り替え毎に BT.CPP より 1 tick 遅れる. そのため20万 tick 中の配達数は BT.CPP 1191 個、kodama 1363 個で一致しない（充電サイクルがずれ、荷物の到着時刻との関係が変わる）. 配達1個あたりの時間（平均 tick 時間 × 20万 ÷ 配達数）でも BT.CPP 175 μs、kodama 4.0 μs で 43倍となり、1 tick あたりの比較と同等.

#### 条件30個の Reactive なツリー

`scenarios/robot.xml`

BT.CPP の苦手な所（毎 tick 評価する条件ノードが多い）に寄せたストレステスト. BT.CPP は66ノード（Reactive な条件30個、30ステップの作業、待機）、kodama は同じ動作を `While` と式中の条件で書いた38ノード. 20万 tick 実行時の tick 時間のパーセンタイル. 1 tick のコストの大半が条件20個の評価のため、[条件の評価](#条件の評価) の `Reactive<N>` に近い結果.

- 作業の各ステップは10 tick で完了し、30ステップ後に最初から再開
- センサ値（`c*`）は10 tick 毎に変化
- 1000 tick 毎に緊急停止（`e*`）が50 tick 間立ち、作業を中断. 解除後は最初からやり直し

![robot](results/charts/robot.svg)

## 他の BT ライブラリとの比較

`bench_libraries`（[`src/libraries.cpp`](src/libraries.cpp)）と [`python/py_trees_benchmark.py`](python/py_trees_benchmark.py). 上記のケースのうち、どのライブラリでも同じ動作に書けるものを計測. 数値は [`results/libraries/latest.csv`](results/libraries/latest.csv).

| ライブラリ | 版 | ツリーの組み立て |
| --- | --- | --- |
| kodama | このリポジトリ | `trees/kodama/` の XML |
| [BehaviorTree.CPP](https://github.com/BehaviorTree/BehaviorTree.CPP) | 4.11.1 | `trees/btcpp/` の XML |
| [bt.cc](https://github.com/hit9/bt.cc) | v0.4.5（`2355947`） | コード（[`src/engines/bt_cc/`](src/engines/bt_cc/)） |
| [BrainTree](https://github.com/arvidsson/BrainTree) | `ff3bc1f` | コード（[`src/engines/brain_tree/`](src/engines/brain_tree/)） |
| [beehive](https://github.com/cbush/beehive) | `b85c156` | コード（[`src/engines/beehive/`](src/engines/beehive/)） |
| [py_trees](https://github.com/splintered-reality/py_trees) | 2.6.0（Python 3.12） | コード（[`python/py_trees_benchmark.py`](python/py_trees_benchmark.py)） |

対象は `traverse` の `Leaf`・`Deep<N>`、`resume` の `Deep<N>`、`guard` の `ReactivePure<N>`、配達ロボット、条件30個の Reactive なツリー. `Wide<N>`・ポート・`Halt` は、ライブラリ毎に仕組みが異なり同じ仕事量にならないため対象外.

ライブラリ毎の違い.

- bt.cc の `Sequence`・`Selector` は毎 tick 先頭から評価（BT.CPP の Reactive 相当）. BT.CPP の `Sequence`・`Fallback` に当たるのは `StatefulSequence`・`StatefulSelector`
- BrainTree には Reactive な合成ノード・`Timeout`・`Retry` がないため、葉と同じく自作（`src/engines/brain_tree/nodes/`）
- bt.cc・BrainTree・beehive には halt がなく、中断されたノードは途中の状態のまま残る. 前の tick に tick されなかったノードは最初からやり直す処理を、自作の葉と、状態を持つライブラリのノード（`RestartAfterInterruption`）に追加
- beehive は再開位置を一番外側の合成ノードにしか持たず、入れ子の Sequence を途中から再開できない. 配達ロボットは書けないため対象外. 毎 tick 確認する条件は、beehive の README に従い別のツリーに分け、作業のツリーの前に毎 tick 実行
- py_trees は Python. 計測方法は C++ 側と同じ

20万 tick 中の配達数は、BT.CPP・bt.cc・BrainTree・py_trees で 1191 個. kodama が異なる理由は[配達ロボット](#配達ロボット)と同じ.

![single leaf](results/libraries/traverse_leaf.svg)
![traverse deep](results/libraries/traverse_deep.svg)
![resume deep](results/libraries/resume_deep.svg)
![guard reactive pure](results/libraries/guard_reactive_pure.svg)
![delivery](results/libraries/delivery.svg)
![robot](results/libraries/robot.svg)

## ツリーの定義

kodama 用（`trees/kodama/`）と BT.CPP 用（`trees/btcpp/`）は、同じ id のツリーが同じ動作. kodama は条件を `If`・`While` の式中で呼ぶため、条件を使うツリー（`guard`・`lifecycle` の `Halt`・`robot`）は構造が異なる. BT.CPP の XML には変数宣言がないため、初期値は kodama 側の `<Variable>` から BT.CPP のブラックボードへ設定.

CSV の `group` はファイル名、`label` はツリー id からサイズを除いたもの、`n` はサイズ（サイズのないケースは 0）. グラフはサイズのあるケースが `charts/<group>_<label>.svg`、ないケースが `charts/<group>.svg`.

葉ノードは両エンジンに同名で登録（1ファイル1ノード、`src/engines/*/nodes/`）. kodama では条件（`Alternate`・`IsPositive`・`IsBatteryLow`）を `Condition` として登録.

| ノード | 動作 |
| --- | --- |
| `Noop` | 常に Success |
| `Running` | 常に Running |
| `Counter` | 入ってから `limit` 回目の tick で Success、それまで Running |
| `Alternate` | Success と Failure を交互に返す（kodama では評価毎に真偽が交互の条件） |
| `IsPositive` | 入力 `x` > 0 で Success（kodama では真） |
| `IsPositiveImpure` | BT.CPP のみ. `IsPositive` と同じ |
| `ReadInteger` | 入力 `in` を読んで Success |
| `WriteInteger` | 出力 `out` に毎回異なる値を書いて Success |
| `IsBatteryLow` | 入力 `battery` < `threshold` で Success（kodama では真） |
| `MoveTo` | 入ったときに `goal` を読み、`ticks` 回目の tick で Success、それまで Running |
| `WaitForItem` | 入力 `visible` > 0 で Success、それまで Running |
| `Grasp` | 1回おきに Failure. 成功時は出力 `holding` に 1 |
| `Charge` | 入力 `battery` が `target` に達するまで Running、出力 `charging` に 1. 終了時と halt で 0 |

## 計測とグラフの作り直し

`behaviortree_cpp` が必要. `results/latest.csv` は以下の状態で `bench_compare` を10回実行し、ケース毎に各列の中央値を取ったもの（`speedup` は中央値同士の比）.

- Windows 側: WSL 起動中に管理者権限で `(Get-Process vmmemWSL).ProcessorAffinity = [IntPtr]0x554` を実行し、VM を P コア（LP2/4/6/8/10）に固定. `wsl --shutdown` で解除
- WSL 側: `taskset -c 2` で 1 vCPU に固定
- 他の重い処理は動かさない

```bash
cmake -S bench -B build-bench && cmake --build build-bench
taskset -c 2 ./build-bench/bench_compare > bench/results/latest.csv
python3 bench/plot.py bench/results/latest.csv bench/results   # tick_latency.svg（トップの README 用）と charts/（このページ用）
```

`results/libraries/latest.csv` は同じ状態で `bench_libraries` と `py_trees_benchmark.py` を50回ずつ交互に実行し、ケース毎の中央値を取ったもの. bt.cc・BrainTree・beehive は CMake がコミットを固定して取得.

```bash
cmake -S bench -B build-bench -DKODAMA_BENCH_LIBRARIES=ON && cmake --build build-bench
taskset -c 2 ./build-bench/bench_libraries > libraries.csv
pip install py_trees==2.6.0
taskset -c 2 python3 bench/python/py_trees_benchmark.py > py_trees.csv
python3 bench/plot_libraries.py bench/results/libraries libraries.csv py_trees.csv   # 複数回分の CSV を渡すと中央値
```

`results/2026-12-02_engine_comparison.csv` は kodama の実行方式（再帰 / SuperNode / ストランド / 混合）選定時の比較記録. 詳細は [`docs/design_ja.md`](../docs/design_ja.md) の「実行方式の比較」.
