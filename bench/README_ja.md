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

Sequence が最後まで終わるまで（1周）の時間. Noop は kodama では `SyncAction`、BT.CPP では `SyncActionNode` なので、どのライブラリも1周 1 tick.

最適化ありの kodama は、続く Noop を1つの `SyncSequence` にまとめ、strand に積まずに順に tick する（[`docs/optimization_ja.md`](../docs/optimization_ja.md)）. N=1024 の1周は kodama 2.3 μs（葉1つあたり約 2.3 ns）、BrainTree 2.6 μs、beehive 4.7 μs、bt.cc 44 μs、BT.CPP 188 μs.

![wide sequence](results/charts/wide_sequence.svg)

#### 深さ

`operations/depth.xml`

| id | 内容 | kodama | 他のライブラリ |
| --- | --- | --- | --- |
| `Sequence<N>` | Sequence を N 段入れ子にし、先端の葉が Running を返し続ける | `Sequence` | Sequence（Running の子から再開） |
| `Check<N>` | N 段の各段で条件を毎 tick 確認し、先端の葉が Running を返し続ける | 各段が `While` | 各段が Reactive な Sequence（最初の子が条件） |

1 tick の時間. 最適化ではなく実行方式（ストランド）の効果を見るため、kodama は最適化を切って計測（最適化ありでは単一子の Sequence が畳まれ、`Sequence<N>` は葉1個になる）. BT.CPP は XML の入れ子を 256 段までしか読めないため、深さは 200 まで.

- `Sequence<N>`: kodama は実行中経路の先端から再開するため、深さによらず約 5 ns で一定. 他のライブラリは毎 tick 根から Running の子をたどり直すため深さに比例（深さ 200 で BrainTree 943 ns、BT.CPP 23.9 μs）
- `Check<N>`: 毎 tick 全段の条件を評価するため kodama も深さに比例（1段あたり約 4.5 ns、深さ 200 で 890 ns）. 深さ 200 で BrainTree 3.7 μs、bt.cc 9.6 μs、BT.CPP 75 μs

![depth sequence](results/charts/depth_sequence.svg)
![depth check](results/charts/depth_check.svg)

#### Script

`operations/script.xml`

| id | 内容 |
| --- | --- |
| `Sequence<N>` | Sequence の下に Script（`x += 1`）を N 個 |

1 tick の時間（どのライブラリも 1 tick で Sequence が終わる）. ビルド時の最適化の効果を見るため、kodama は最適化あり・なしの両方を計測. 最適化ありでは隣り合う Script を1つにまとめる（[`docs/optimization_ja.md`](../docs/optimization_ja.md)）. BT.CPP は `Script` ノード. bt.cc・BrainTree・beehive・py_trees にはスクリプトがないため、同じ処理を C++・Python の葉（`Increment`）で記述（スクリプトの解釈がない分、これらに有利）.

N=256 で kodama は最適化あり 575 ns、なし 1.9 μs（3.3倍）. C++ の葉の beehive（1.1 μs）より速い. BT.CPP は Script 1個につき1回メモリを確保し 120 μs.

![script sequence](results/charts/script_sequence.svg)

#### SubTree

`operations/subtree.xml`

| id | 内容 |
| --- | --- |
| `Nest<N>` | SubTree を N 段入れ子にし、各段でキー `x` を引数で渡す. 先端の葉（`Observe`）は `x` を読みながら Running を返し続ける |

1 tick の時間. kodama は最適化あり・なしの両方を計測. kodama は SubTree を構築時に展開し、キーもスロットに解決する（最適化の有無によらない）. BT.CPP は SubTree ごとにノードとブラックボードを持ち、引数はリマップで親のブラックボードにつなぐ. bt.cc（`Subtree`）・beehive（`tree()`）のツリーは引数を取らないため、`x` はコードで直接渡す. BrainTree・py_trees には SubTree の仕組みがないため対象外.

kodama は最適化の有無によらず、深さによらず約 6 ns で一定. 他のライブラリは深さに比例し、深さ 200 で beehive 254 ns、bt.cc 1.9 μs、BT.CPP 31.4 μs（1段あたり約 155 ns. リマップされたキーの読み込みで親のブラックボードをたどるため）.

![subtree nest](results/charts/subtree_nest.svg)

### シナリオ系

ロボットを想定した6種のツリーを20万 tick 実行し、tick 時間の分布（平均・p50・p99・p99.9・最大）を計測. 20万 tick 後の成果（配達数・得点）を標準エラーに出し、ライブラリ間で同じように動いたかを確認.

| シナリオ | ツリー | ノード数 | 内容 |
| --- | --- | ---: | --- |
| [配達ロボット](#配達ロボット) | `scenarios/delivery.xml` | 15 | コンベアで荷物を拾って棚へ運ぶ. 電池が減ったら充電 |
| [玉入れシューター](#玉入れシューター) | `scenarios/shooter.xml` | 6 | 装填を待ち、光っている的を狙って撃つ |
| [ライントレース配送](#ライントレース配送) | `scenarios/relay.xml` | 17 | スタートでバトンをつかみ、信号のある3つのチェックポイントを通ってゴールへ運ぶ |
| [玉拾い](#玉拾い) | `scenarios/collector.xml` | 42 | 4つのゾーンを回り、玉があればゴールへ運ぶ. 電池が減ったら充電 |
| [色分け](#色分け) | `scenarios/sorter.xml` | 203 | 2つのフィーダーからブロックを受け取り、色・ボーナス色・不良品で箱を分けて入れる. 詰まり・認識の失敗・落下・満杯の箱・充電・タイムアウトに対応 |
| [総合チーム戦](#総合チーム戦) | `scenarios/match.xml` | 72 | 審判の局面に従い、自動ルート・回収と射撃・駐車を行う |

ノード数は kodama の XML で SubTree を展開して数えたもの.

- 配達ロボットは [`example/trees/delivery.xml`](../example/trees/delivery.xml) と同じ構成. 葉は決まった tick 数で終わり、センサはベンチが10 tick 毎に書き換える
- ほかの5種は、ROS 2 で動くロボット向けに書くのと同じ形で手書きしたロボコンのツリー. ロボット・競技場・審判は [`src/scenarios/robot.cpp`](src/scenarios/robot.cpp)（py_trees は [`python/robot.py`](python/robot.py)）の模擬で、全ライブラリが同じものを使う
  - Nav2・アーム・発射機はアクションサーバー. `NavigateTo`・`LineTrace`・`Aim`・`MoveArm` はアクションクライアントで、始めにゴールを送り、Running の間は状態を見て、halt で取り消す
  - グリッパーとカメラはサービス（`Grasp`・`Release`・`Shoot`・`DetectTarget`・`DetectColor`）. 1 tick で終わる
  - センサと審判はトピック. 10 tick 毎に、購読コールバックと同じようにツリーへ書く（kodama は `tree->post()`、BT.CPP・BrainTree・py_trees はブラックボード、bt.cc・beehive はメンバー変数）. ツリーは毎 tick（10 ms のタイマー）tick する
- ツリーは自分でループする: kodama・BT.CPP は `KeepRunningUntilFailure` + `ForceSuccess`、bt.cc は `Repeat(-1)`、BrainTree は `Repeater`、py_trees は `Repeat(num_success=-1)` + `FailureIsSuccess`. beehive には繰り返しのノードがないので、終わったら呼び出し側が最初から回す
- すぐ終わる葉（サービス・ブラックボードへの書き込み）は kodama では `SyncAction`、BT.CPP では `SyncActionNode` で、前のノードと同じ tick に進む
- 各ライブラリの葉は `src/engines/*/robot/`、ツリーは `trees/{kodama,btcpp}/scenarios/`・`src/engines/{bt_cc,brain_tree,beehive}/scenarios.cpp`・`python/robocon.py`
- `bench_compare` にグループ名を渡すと、そのグループだけを計測（例: `bench_compare shooter match`）
- 成果の違いは以下の動作の違いによる
  - kodama は 1 tick に `Action`（複数 tick にまたがるノード）を1つしか進めないため、`Action` が終わると次の `Action` は他より 1 tick 遅れて始まる（`SyncAction` は同じ tick に進む）. 1 tick あたりの時間を比べるときは、進んだ仕事の量が違うことに注意
  - bt.cc・py_trees の `Retry` は次の tick でやり直す（BT.CPP・BrainTree・kodama は同じ tick でやり直す）
  - bt.cc・BrainTree・beehive は halt がなく、中断されたゴールが取り消されない. 試合時間切れや非常停止のあとも、新しいゴールに置き換わるまでロボットは走り続ける
  - bt.cc の `Case` は毎 tick 確認するため、総合チーム戦では審判が局面を変えるとすぐに抜ける（kodama の `Switch`・BT.CPP の `Switch3` は入るときに1回選ぶ）

#### 配達ロボット

`scenarios/delivery.xml`

コンベアで荷物を拾って棚へ運搬し、電池が減ると作業を中断して充電. SubTree（引数リマップ）・`Timeout`・`Retry`・`Script`・出力ポートを使用し、毎 tick 確認する条件は電池のみ. kodama の `While` は BT.CPP では `ReactiveSequence` + `Inverter`、`If` は `_skipIf` で記述.

- `MoveTo` は `ticks` tick で完了（コンベア・棚へ40 tick、充電場所へ30 tick）
- センサ更新は10 tick 毎. 電池は1減少（充電中は3増加）. 荷物は120 tick 毎にコンベアに到着し、掴むと消える
- `Grasp` は1回おきに失敗し、`Retry` で再試行
- 電池が30未満で作業を中断し、90まで充電. 荷物を保持したまま中断した場合は拾い直さず運搬

![delivery](results/charts/delivery.svg)

20万 tick 中の配達数は BT.CPP・bt.cc・BrainTree・py_trees で 1191 個、kodama で 1363 個. kodama は 1 tick に Action を1つしか進めないため、Action の切り替え毎に他より 1 tick 遅れ、充電サイクルと荷物の到着時刻の関係が変わる. 配達1個あたりの時間（平均 tick 時間 × 20万 ÷ 配達数）は BT.CPP 344 μs、kodama 7.0 μs で 49倍となり、1 tick あたりの比較（平均で 43倍）と同程度.

#### 玉入れシューター

`scenarios/shooter.xml`

固定の発射機. 装填された玉を、光っている的に撃つ. 非常停止の間は全体を止める（毎 tick 確認）.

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

- 玉は40 tick 毎に装填される. 的は3つで、光る的が500 tick 毎に変わる. 狙うのに 6 tick. 撃ったときに狙った的が光っていれば得点
- 非常停止は3000 tick 毎に50 tick 間

![shooter](results/charts/shooter.svg)

p50 は kodama 44 ns、beehive 52 ns、BrainTree 86 ns、bt.cc 290 ns、BT.CPP 1.4 μs. 得点はすべて 5049. BT.CPP は 1 tick に1回メモリを確保し、kodama は確保しない.

#### ライントレース配送

`scenarios/relay.xml`

スタートへ戻ってバトンをつかみ、3つのチェックポイントで信号が青になるのを待ちながらライントレースし、ゴールに置く. 1回運ぶと得点. 試合時間を過ぎたら走らない（毎 tick 確認）.

- チェックポイントまでの走行は 15〜30 tick. ライン上に障害物がある間（230 tick 毎に20 tick 間）は止まる
- バトンは100 tick 毎にスタートに置かれる. `Grasp` は1回おきに滑り、3回まで試す. 信号は60 tick 毎に変わる
- 試合時間は18000 tick で、17000 tick を過ぎたら次の試合まで走らない

![relay](results/charts/relay.svg)

p50 は kodama 45 ns、beehive 64 ns、BrainTree 72 ns、bt.cc 531 ns、BT.CPP 1.6 μs. 得点は kodama 1036、BT.CPP・bt.cc・py_trees 1105、BrainTree・beehive 1171. halt がないと、試合時間が切れたあともロボットが走り続け、次の試合で早く着くため. 1点あたりの時間（平均 tick 時間 × 20万 ÷ 得点）は kodama 9.9 μs、BT.CPP 294 μs（30倍）.

#### 玉拾い

`scenarios/collector.xml`

ゾーン A〜D を順に回り、玉があればつかんでゴールへ運ぶ. 電池が 30 を切ったら中断し（毎 tick 確認）、充電場所へ行って 90 まで充電.

- 各ゾーンに400〜550 tick 毎に玉が置かれる. 走行は 12〜24 tick
- 電池は10 tick 毎に1減り、充電場所で充電している間は3増える

![collector](results/charts/collector.svg)

p50 は kodama 46 ns、BrainTree 66 ns、bt.cc 678 ns、BT.CPP 2.0 μs. 得点は 1687〜1711. 1点あたりの時間は kodama 6.6 μs、BT.CPP 235 μs（36倍）.

#### 色分け

`scenarios/sorter.xml`

2つのフィーダーの、詰まっておらずブロックが来ている方へ行き（A が先. どちらにもなければ A で待つ）、つかんで色を見て箱に入れる. 審判が指定したボーナス色はボーナス箱へ（`Fallback` + `If`）、それ以外は `Switch5` で赤・緑・青・黄の箱、黒（不良品）と認識できなかったものは不良品の箱へ. SubTree は `Sort`・`Pick`（×3）・`Identify`・`Place`（×5）・`SwapBin`（×5）・`Reject`（×2）・`Recharge`.

- 受け取り: フィーダーが詰まっていたら横のボタンへ行ってアームで押し（`MoveArm pose="press"`）、解けるまで待つ. ブロックを待つ間に詰まったらやり直す（`While`）. つかめたことは `holding` で確かめる
- 色認識: `unknown` なら手首を回して（`MoveArm pose="rotate"`）見直す. 2回まで
- 箱に入れる: 走行とアームの姿勢合わせは同時（`ParallelAll`）. 運ぶ間は `holding` を毎 tick 見て、落としたらフィーダーからやり直す（`While`）. 色の箱は8個、ボーナス箱は4個で満杯. 満杯の箱は置き場へ戻し、空き箱を持ってきて置く. 空き箱がなければ補充を待つ. 入れたら手を離れたことを `holding` で確かめる
- 電池が30を切ったら、持っているブロックを不良品の箱に置いてから、充電場所で90まで充電する. タイムアウトの間は start へ戻って待つ. 非常停止の間は全体を止める
- 得点は、色の箱に同じ色で1点、ボーナス箱にボーナス色で2点、不良品の箱に黒で1点. 満杯の箱に入れるとあふれて0点

競技場の模擬:

- ブロックはフィーダー A に50 tick 毎、B に80 tick 毎に届く. 色は決まった順（赤・緑・青・黄・黒）. 走行は 8〜22 tick、フィーダーと横のボタンの間は 3 tick
- A は700 tick 毎、B は900 tick 毎に詰まり、ボタンを押すまで届かない・取れない
- 色認識は7回に1回 `unknown`. つかんだブロックの13個に1個は、15 tick 後に落ちる
- ボーナス色は1000 tick 毎に変わり、そのとき審判がボーナス箱を空にする. 予備の空き箱は3つで、1500 tick 毎に補充
- タイムアウトは7000 tick 毎に100 tick 間、非常停止は5000 tick 毎に50 tick 間. 電池は10 tick に1減る
- `WaitFor` の `value`（既定 `true`）で、センサが `false` になるのを待つ（各ライブラリの `WaitFor` に追加）

![sorter](results/charts/sorter.svg)

p50 は kodama 45 ns、BrainTree 125 ns、bt.cc 2.0 μs、BT.CPP 2.3 μs. p99.9 は kodama 548 ns、BT.CPP 21 μs で、BT.CPP は 1 tick に 4.5 回メモリを確保する（ブラックボードに書く色の文字列など）. 得点は kodama 2640、BT.CPP・py_trees 2688、bt.cc 2715、BrainTree 2740. 非常停止・タイムアウト・電池・落下・詰まりをなくすと BT.CPP・bt.cc・BrainTree は同点（5004）で、差は中断のされ方（halt の有無、`Retry` の時機）による. 1点あたりの時間は kodama 5.4 μs、BT.CPP 182 μs（34倍）.

#### 総合チーム戦

`scenarios/match.xml`

1試合18000 tick. 審判が局面（`setup`、1500 tick までの `auto`、`teleop`、16500 tick からの `endgame`）を送る. `auto` では決まったルートで2球撃つ. `teleop` では玉のあるゾーンへライントレースして拾い、光っている的に撃つ. 玉がなければ中央で待ち、電池が 30 を切ったら充電. `endgame` では駐車する. 非常停止の間は全体を止める.

- 6つのゾーンそれぞれに400 tick 毎に玉が置かれる. 相手ロボットが道をふさいでいる間（310 tick 毎に40 tick 間）は走行が止まる
- 非常停止は9000 tick 毎に100 tick 間
- ツリーは `Switch3` で局面を1回選んで根に戻るため、外側の `While` は `loop_count="1"`. kodama の `While` は同じ tick のうちに子を繰り返すので、回数を決めないと、すぐ終わる局面（`setup`）で1 tick の中を回り続ける

![match](results/charts/match.svg)

p50 は kodama 52 ns、BrainTree 125 ns、bt.cc 888 ns、BT.CPP 4.1 μs. p99.9 は kodama 661 ns、BT.CPP 32 μs で、BT.CPP は 1 tick に 7.2 回メモリを確保する. 得点は 2127〜2217. 1点あたりの時間は kodama 7.5 μs、BT.CPP 357 μs（48倍）.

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
