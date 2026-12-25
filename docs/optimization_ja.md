# 最適化

[English](optimization.md) | 日本語

構築時に、中間表現（`ir::Tree`）を実行結果を変えずに書き換え. 主な対象は SubTree の展開でできる入れ子や不要なノード. BehaviorTree.CPP は XML の構造がそのまま実行時の構造.

- 既定で有効. `TreeBuilder::set_optimization(false)` で無効化
- 最適化の種類毎に1つの Optimizer（`src/builder/optimizer/`）. 各 Optimizer の内容と結果が変わらない理由は各ヘッダに記載
- 入口の `Optimizer` が木を葉から根へ走査し、ノード毎に各 Optimizer を書き換えがなくなるまで適用

## 「実行結果を変えない」の範囲

最適化の前後で同一:

- Action・独自デコレータ・独自制御ノードの呼び出し順
- 根が返す Success / Failure の順
- Blackboard への書き込み. キーとスロットの型も不変

変わるもの:

- ノードの数と添字（`Tree::size()`・`Tree::running_path()`）
- 到達しない葉は生成しない
- 終了までの tick 数（減る方向のみ）. 子が1つの `Parallel` は外れ、Action に数えなくなるため
- Condition の呼び出し回数. 式に副作用がない前提で畳むため（`IsBatteryLow(...) && false` → `false`）

## 主な書き換え

| 種類 | 例 |
| --- | --- |
| 定数の畳み込み | `x && false` → `false`、`AlwaysSuccess` → 定数 |
| リテラルの条件で決まる分岐の除去 | SubTree に `enabled="true"` を渡した `If(enabled, x)` → `x` |
| 不要なデコレータの除去 | `Inverter(Inverter(x))` → `x`、`Repeat(1)`・`Delay(0)` → 子 |
| 入れ子の平坦化 | `Sequence(a, Sequence(b, c))` → `Sequence(a, b, c)`（同じ種類同士のみ） |
| 定数の子の除去 | 止める定数より後ろの子を削除 |
| 子が1つの制御ノードの除去 | `Sequence(x)` → `x` |
| すぐ終わる子のまとめ | `Sequence(a, b, Move)` → `Sequence(SyncSequence(a, b), Move)`. `SyncAction`・`Script`・定数が2つ以上続くところを、strand に積まず続けて tick する1つの葉に（`Sequence`・`Fallback` のみ） |
| スロット配置 | 未作成のキーをアラインメント順に1つの領域へ |

## 性能

クラウド VM（Intel Xeon 2.3GHz・4 vCPU）、GCC 13.3、Release. 1 tick の平均.

| ケース | なし | あり |
| --- | ---: | ---: |
| 子が1つの `Sequence` を16段 | 161 ns | 7.2 ns |
| `Inverter(Inverter(葉))` × 8 | 21 ns | 10.7 ns |
| `Repeat(1)` + `Delay(0)` × 8 | 47 ns | 10.7 ns |
| Running の葉の再開（`Sequence` 16段の下） | 5.5 ns | 5.3 ns |

効果があるのはノードに初めて入るときと、子の終了後に上へ戻るとき. Running 中の再開は strand の先端からのため、最適化の有無によらず深さに非依存.

## テスト

- `test/builder/test_optimizer.cpp`: 書き換えの種類毎に、最適化後の木の形を確認
- `test/fuzz/test_reference_fuzz.cpp`: ランダムなツリーを参照実装と最適化なし・ありで実行し、イベントログの一致を確認
