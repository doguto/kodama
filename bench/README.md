# ベンチマーク

kodama と BehaviorTree.CPP 4.11.1 を、同じマシン・同じバイナリの中で同じツリーを使って比べた結果。数値は 1 tick あたりの時間（`bench/results/latest.csv`）。WSL2（Intel Core i7-13700H、GCC 15.2）で計測している。WSL の VM（`vmmemWSL`）を P コア5個（各物理コアのスレッド1つずつ）に固定し、WSL の中でも `taskset` で 1 vCPU に固定したうえで、10回実行した中央値。10回の四分位範囲は、ケースの中央値で 3%、大きいものでも 10%（`delivery`・`robot` の p99 以上を除く）。

木の幅・深さ N を変えるケース（`traverse` の `Wide`・`Deep`、`resume` の `Deep`）は、N を横軸にした両対数の線グラフにしている。線の傾きが N に対する伸び方（傾き1なら N に比例、水平なら一定）を、2本の線の縦の間隔が速度比を表す。ほかは棒グラフで、ケースごとに縦軸を分けている。差の大きさは、棒の高さではなく、上の「× faster」と数値で比べてほしい。

ベンチマークは2種類ある。

- **特定の操作**（`trees/*/operations/`）: 操作を1つに絞った小さなツリーで、1 tick の時間を比べる
- **ツリー全体**（`trees/*/scenarios/`）: ロボットのツリーを20万 tick 回し、tick 時間の分布を比べる

どちらも葉の処理は軽くして、エンジン側のコストを測る。

kodama は構築時に木を最適化する（[`docs/optimization.md`](../docs/optimization.md)）。`results/` の結果は最適化なしで計測した値。最適化すると、子が1つの `Sequence` を入れ子にしただけの `traverse.xml` の `Wide1`・`Deep<N>`、`resume.xml` の `Deep<N>` は葉1個（`Deep` は先端の葉）になる。ほかのツリーは書き換える所がなく、結果は変わらない。エンジンの素の走査コストを比べたいときは、`src/engines/kodama/tree.cpp` で `set_optimization(false)` にする。

## ツリー全体

### 配達ロボット（`scenarios/delivery.xml`）

[`example/trees/delivery.xml`](../example/trees/delivery.xml) と同じ形の、普通のツリー。コンベアで荷物を拾って棚へ運び、電池が減ったら途中でも充電に割り込む。SubTree（引数のリマップ）・`Timeout`・`Retry`・`Script`・出力ポートを使い、毎 tick 確かめる条件は電池の1つだけ。kodama の `While` は BT.CPP では `ReactiveSequence` + `Inverter`、`If` は `_skipIf` で書いている。

- 移動は `MoveTo` が `ticks` tick かけて終わる（コンベアと棚へ40 tick、充電場所へ30 tick）
- センサ（10 tick に1回）：電池は1減る（充電中は3増える）。荷物は120 tick に1個コンベアに届き、つかむと消える
- `Grasp` は1回おきに失敗し、`Retry` でつかみ直す
- 電池が30を下回ると作業を中断して充電に向かい、90まで充電する。荷物を持ったまま中断したときは、拾い直さずに運ぶ

![delivery](results/charts/delivery.svg)

kodama は 1 tick に Action を1つしか進めないので、Action が切り替わるたびに BT.CPP より 1 tick 遅れる。そのため、20万 tick の間の配達数は BT.CPP が 1191 個、kodama が 1363 個と一致しない（充電サイクルの長さがずれ、荷物の届く時刻との位置関係が変わる）。1 tick の仕事量はそろっていないが、配達1個あたりの時間（平均の tick 時間 × 20万 ÷ 配達数）で比べても、BT.CPP 175 μs、kodama 4.0 μs で 43倍になり、1 tick あたりの比較と変わらない。

### 条件30個の Reactive なツリー（`scenarios/robot.xml`）

BT.CPP の苦手な所（毎 tick 評価する条件ノードの多さ）に寄せたストレステスト。BT.CPP は66ノード（Reactive の条件30個、30ステップの作業、待機）、kodama は同じ動きを `While` と式の中の条件で書いた38ノードの木を、20万 tick 回したときの tick 時間のパーセンタイル。1 tick のコストのほとんどが条件20個の評価なので、[条件の評価](#条件の評価operationsguardxml) の `Reactive<N>` に近い結果になる。

- 作業の各ステップは10 tick で終わり、30ステップ終えると最初からやり直す
- センサ値（`c*`）が10 tick に1回変わる
- 1000 tick に1回、緊急停止（`e*`）が50 tick の間立ち、作業を中断する。解除されると作業は最初からやり直す

![robot](results/charts/robot.svg)

## 特定の操作

### ツリーをたどる（`operations/traverse.xml`）

| id | 中身 |
| --- | --- |
| `Leaf` | 葉1個だけ |
| `Wide<N>` | Sequence の下に Noop を N 個。kodama は 1 tick にアクションを1つしか tick しないので、1 tick で進むのは Noop 1個（BT.CPP は N 個すべて）。1 tick の時間は同じ仕事量の比較にならない |
| `Deep<N>` | Sequence を N 段入れ子にし、先端が Noop |

![traverse](results/charts/traverse.svg)
![traverse wide](results/charts/traverse_wide.svg)
![traverse deep](results/charts/traverse_deep.svg)

### Running からの再開（`operations/resume.xml`）

| id | 中身 |
| --- | --- |
| `Deep<N>` | Sequence を N 段入れ子にし、先端の葉が Running を返し続ける |

kodama は実行中の経路の先端から再開するので、深さに関係なく一定になる。

![resume deep](results/charts/resume_deep.svg)

### 条件の評価（`operations/guard.xml`）

N 個の条件のあとに Running のアクションを置く。kodama では条件を木の葉にせず、`If`・`While` の式の中で `IsPositive(x: x) && ...` と呼ぶ。

| id | BT.CPP | kodama |
| --- | --- | --- |
| `Sequence<N>` | Sequence（入るときだけ評価） | `If` |
| `ReactivePure<N>` | ReactiveSequence、純粋な条件（入力に変化なし） | `While`（毎 tick 評価する。kodama に純粋な条件の区別はない） |
| `ReactiveImpure<N>` | ReactiveSequence、純粋でない条件（毎 tick 評価が必要） | `While`（`ReactivePure<N>` と同じ木） |

![guard sequence](results/charts/guard_sequence.svg)
![guard reactive pure](results/charts/guard_reactive_pure.svg)
![guard reactive impure](results/charts/guard_reactive_impure.svg)

### ポートの読み書き（`operations/port.xml`）

| id | 中身 |
| --- | --- |
| `ReadBlackboard` | ブラックボードのキー（`{k}`）から読む |
| `ReadLiteral` | リテラルから読む |
| `Write` | 出力ポートに書く |

![port](results/charts/port.svg)

### 葉の開始・終了と中断（`operations/lifecycle.xml`）

| id | 中身 |
| --- | --- |
| `StartAndSucceed` | 毎 tick 葉に入り、1 tick で Success になる |
| `Halt` | 条件が1 tick おきに偽になり、Running の作業がそのたびに中断される（BT.CPP は ReactiveSequence、kodama は `While`） |

![lifecycle](results/charts/lifecycle.svg)

### デコレータ（`operations/decorator.xml`）

| id | 中身 |
| --- | --- |
| `TimeoutNoop` | Noop を Timeout で包む |

![decorator](results/charts/decorator.svg)

## ツリーの定義

kodama 用（`trees/kodama/`）と BT.CPP 用（`trees/btcpp/`）は、同じ id のツリーが同じ動きをする。kodama は条件を `If`・`While` の式の中で呼ぶので、条件を使うツリー（`guard`・`lifecycle` の `Halt`・`robot`）は構造が違う。BT.CPP の XML には変数の宣言がないので、初期値は kodama 側の `<Variable>` を読んで BT.CPP のブラックボードに入れる。

CSV の `group` はファイル名、`label` はツリーの id からサイズを除いたもの、`n` はサイズ（サイズのないケースは 0）。グラフは、サイズのあるケースが `charts/<group>_<label>.svg`、サイズのないケースが `charts/<group>.svg` にまとまる。

葉ノードは両エンジンに同じ名前で登録してある（1ファイル1ノードで `src/engines/*/nodes/`）。kodama では、条件（`Alternate`・`IsPositive`・`IsBatteryLow`）は `Condition` として登録する。

| ノード | 動き |
| --- | --- |
| `Noop` | 毎回 Success |
| `Running` | 毎回 Running |
| `Counter` | 入ってから `limit` 回目の tick で Success、それまでは Running |
| `Alternate` | Success と Failure を交互に返す（kodama では評価のたびに真と偽を交互に返す条件） |
| `IsPositive` | 入力 `x` > 0 なら Success（kodama では真になる条件） |
| `IsPositiveImpure` | BT.CPP のみ。`IsPositive` と同じ |
| `ReadInteger` | 入力 `in` を読んで Success |
| `WriteInteger` | 出力 `out` に毎回違う値を書いて Success |
| `IsBatteryLow` | 入力 `battery` < `threshold` なら Success（kodama では真になる条件） |
| `MoveTo` | 入ったときに `goal` を読み、`ticks` 回目の tick で Success、それまでは Running |
| `WaitForItem` | 入力 `visible` > 0 なら Success、それまでは Running |
| `Grasp` | 1回おきに Failure。成功したら出力 `holding` に 1 を書く |
| `Charge` | 入力 `battery` が `target` になるまで Running で、出力 `charging` に 1 を書く。終わったときと halt で 0 |

## 計測とグラフの作り直し

`results/latest.csv` は、次の状態で `bench_compare` を10回走らせ、ケースごとに各列の中央値を取ったもの（`speedup` は中央値どうしの比）。

- Windows 側：WSL を起動したまま、管理者権限で `(Get-Process vmmemWSL).ProcessorAffinity = [IntPtr]0x554` を実行し、VM を P コア（LP2/4/6/8/10）に固定する。`wsl --shutdown` で元に戻る
- WSL 側：`taskset -c 2` で 1 vCPU に固定する
- ほかに重い処理を動かさない

```bash
cmake -S bench -B build-bench && cmake --build build-bench
taskset -c 2 ./build-bench/bench_compare > bench/results/latest.csv
python3 bench/plot.py bench/results/latest.csv bench/results   # tick_latency.svg（トップの README 用）と charts/（このページ用）
```

`results/2026-12-02_engine_comparison.csv` は、kodama の実行方式を決めるときに4方式（再帰 / SuperNode / ストランド / 混合）を比べた記録。詳しくは [`docs/design.md`](../docs/design.md) の「実行方式の比較」を参照。
