# R2 のシナリオ

R2 のツリー（別リポジトリ）を kodama-bench で動かすためのシナリオ。ツリーの場所は環境変数 `R2_ROOT` で渡す。

```bash
export R2_ROOT=~/path/to/r2
cd benchmarker/scenarios/r2
../../build/kodama-bench arena.yaml --timeline
# まとめて用意から（リポジトリの根で）: R2_ROOT=~/path/to/r2 ./benchmarker/scripts/run.sh r2/arena --timeline
```

| ファイル | 内容 |
| --- | --- |
| `arena.yaml` | arena エリアを単体で 30 秒。中段・上段への受け渡しのループまで進む |
| `all.yaml` | 全体（`BehaviorTree`）。0.3 秒で weapon エリアの `Repeat -1 { CmdVelPublisher }` に入り、tick が返らなくなる（kodama-bench は runaway として止める。下記） |
| `models.xml` | ノードの型情報。`models_from_source.py $R2_ROOT` で R2 のソースから作り直せる |

## 分かっていること

- `all_weapon_area.xml` の `Repeat num_cycles="-1"` が同期ノード `CmdVelPublisher` だけを囲む箇所は、BT.CPP でも kodama でも 1 回の tick の中で無限ループになる（`all.yaml` はここで止まる）。意図が「毎 tick 1 回送る」なら `KeepRunningUntilFailure` にする
- その手前の `Parallel(success_count=1, failure_count=1) { CheckSpearHeadExistence, AlwaysFailure }` は、`CheckSpearHeadExistence` が `onStart()` で必ず RUNNING を返すため、BT.CPP の仕様では毎回その tick で Failure になる（kodama も同じ）
- arena を単体で動かすと `catched_kfs_count` を定義する場所がない（kodama は実行前に検出する）。`arena.yaml` では `vars` で与えている
- MF エリアは `CalculateMfPlan`・`CurrentBlockid`・`CalculateSequenceParams` の出力で分岐が決まる。本番に近い動きを見るには、これらの `outputs` に値の列を与える必要がある
- R2 の runner は `tickOnce()` を使っている。Running の間は毎 tick 条件変数で 0ms 待ち、通常のスレッドでは timer slack（既定 50µs）の分だけ遅れる。`btcpp-exact`（`tickExactlyOnce()`）との差がそのコスト
