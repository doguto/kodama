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
| `match.yaml` | **試合 1 回分（3 分）**。初期化 → 道場 → 梅花林（ブック 3 個を拾う）→ アリーナ（中段・上段に置く）まで進む。葉のふるまいは R2 のソースの実装（同期ノードか、何を待つか）、値はルールブックに合わせている |
| `arena.yaml` | arena エリアを単体で 30 秒。中段・上段への受け渡しのループまで進む |
| `all.yaml` | 全体を書き換えなし・仮のふるまいで動かす。0.3 秒で `Repeat -1 { CmdVelPublisher }` に入り、tick が返らなくなる（下記） |
| `models.xml` | ノードの型情報。`models_from_source.py $R2_ROOT` で R2 のソースから作り直せる |

## 分かっていること

- **同期ノードだけのループで、1 回の tick が返らない箇所が 2 つある**（kodama も BT.CPP も同じ。kodama-bench は runaway として止める）
  - `all_weapon_area.xml`：`Repeat num_cycles="-1"` が `CmdVelPublisher` だけを囲む。`match.yaml` は `rewrite: [synchronous_infinite_repeat]` で `KeepRunningUntilFailure` に直して読む
  - `CatchKfs`：`Timeout { RetryUntilSuccessful -1 { CalculateKfsDetectionSlideVy → ForceFailure{CmdVelPublisher} } }`。`flipped` が true になるまで tick の中で回り続けるので、その間は `Timeout` も効かず、並列の他の枝も止まる。実機では別スレッドがセンサ値を書き換えたときに抜けているはず。`match.yaml` では 3 回目で `flipped: true` を返す
- `Parallel { Check… / WaitFor…, Delay N { AlwaysFailure } }` は「N ms 以内に確認できなければ失敗」というタイムアウトの書き方で、仮想時計で正しく動く
- arena を単体で動かすと `catched_kfs_count` を定義する場所がない（kodama は実行前に検出する）。`arena.yaml` では `variables` で与えている
- アリーナの `Repeat -1` には終わる条件がなく、ブックが無くなっても上段への受け渡しを繰り返す
- **BT.CPP 4.6 系は `next_block_id != -99` をパースできない**（`!=` の直後のマイナス）。新しい BT.CPP（4.11 で確認）は読める
- R2 の runner は `tickOnce()` を使っている
  - Running の間は毎 tick 条件変数で 0ms 待ち、通常のスレッドでは timer slack（既定 50µs）の分だけ遅れる。`btcpp` と `btcpp-exact` の差がそのコスト
  - `tickExactlyOnce()` に変えると、この待ちは消えるが、`Repeat` の子が 1 tick で終わったときの次の周回が次の tick に回る（`tickOnce` は同じ tick のうちに続ける）。kodama は `tickOnce` と同じ動き
