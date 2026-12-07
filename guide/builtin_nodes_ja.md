# 組み込みノード

[English](builtin_nodes.md) | 日本語

登録せずに使えるノード. 数値の属性は整数リテラルのみ.

## Control

| ノード | 属性 | 動き |
| --- | --- | --- |
| `Sequence` | | 子を順に実行. 1つでも `Failure` なら `Failure`、全部 `Success` なら `Success` |
| `SequenceWithMemory` | | `Sequence` と同じ. ただし `Failure` のあと次に入ると、失敗した子から再開 |
| `Fallback` | | 子を順に実行. 1つでも `Success` なら `Success`、全部 `Failure` なら `Failure` |
| `Parallel` | `success_count`・`failure_count` | 子を同時に実行. 成功数か失敗数がしきい値に達したら終了し、残りを中断. 既定は全部成功で `Success`、1つ失敗で `Failure` |
| `ParallelAll` | `max_failures` | 子を同時に実行し、全部終わるまで待つ. 失敗数が `max_failures`（既定 1）以上なら `Failure` |
| `IfElse` | `if` | 入ったときに条件を評価し、真なら1つめ、偽なら2つめの子を実行. 子は2つ |
| `Switch` / `SwitchN` | `variable`・`case_1`…`case_N` | `variable` が `case_i` と等しい最初の子を実行. どれにも当たらなければ最後の子. 子は N+1 個 |

- `Parallel`・`ParallelAll` のしきい値の負の値は後ろから数える（`-1` は子の数）
- `Sequence`・`Fallback` は Running の子から再開し、前の子を評価し直さない. 条件を見張り続けるには `While`

## Decorator

| ノード | 属性 | 動き |
| --- | --- | --- |
| `If` | `if`・`else` | 入ったときに条件を評価. 真なら子を実行、偽なら `else`（既定 `Success`） |
| `While` | `if`・`else`・`loop_count` | 条件が真の間、子を繰り返す. 子が Running の間も毎 tick 評価し、偽になったら子を中断して `else`（既定 `Failure`）. 子が `Failure` なら `Failure`. `loop_count` 回（既定 `-1` は無限）で `Success` |
| `Inverter` | | `Success` と `Failure` を反転 |
| `ForceSuccess` | | 常に `Success` |
| `ForceFailure` | | 常に `Failure` |
| `Repeat` | `cycles`（必須） | 子が `Success` なら繰り返し、`cycles` 回で `Success`. `Failure` なら `Failure`. `-1` は無限 |
| `Retry` | `attempts`（必須） | 子が `Failure` なら繰り返し、`attempts` 回で `Failure`. `Success` なら `Success`. `-1` は無限 |
| `Timeout` | `milliseconds`（必須） | 時間内に子が終わらなければ中断して `Failure` |
| `Delay` | `milliseconds`（必須） | 待ってから子を実行 |
| `KeepRunningUntilFailure` | | 子が `Success` なら次の tick にまた実行. `Failure` で `Failure` |

`else` は `Success` か `Failure`. 条件の書き方は [script_ja.md](script_ja.md).

## Action

| ノード | 属性 | 動き |
| --- | --- | --- |
| `AlwaysSuccess` | | `Success` |
| `AlwaysFailure` | | `Failure` |
| `Sleep` / `Wait` | `milliseconds` | 時間が経つまで `Running`、その後 `Success` |
| `Script` | `code` | 代入文を実行して `Success` |

## その他

| 要素 | 内容 |
| --- | --- |
| `SubTree` | 別のツリーを呼ぶ. [tree_definition_ja.md](tree_definition_ja.md) |
| `Variable` | キーの型を宣言. [tree_definition_ja.md](tree_definition_ja.md) |

## BehaviorTree.CPP の属性名

`num_cycles`（`Repeat`）・`num_attempts`（`Retry`）・`msec`（`Timeout`）・`delay_msec`（`Delay`）も使える. `RetryUntilSuccessful` は `Retry` の別名.
