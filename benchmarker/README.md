# kodama-bench

シナリオに沿ってビヘイビアツリーを動かし、kodama と BehaviorTree.CPP を同じ条件で比べる。葉はモックに置き換え、センサや指令の値はシナリオから流し込む。

```bash
cmake -S benchmarker -B benchmarker/build -DCMAKE_PREFIX_PATH=<BT.CPP のインストール先>
cmake --build benchmarker/build
cd benchmarker/examples && ../build/kodama-bench pick_and_place.yaml --timeline
```

依存: yaml-cpp（ROS 2 Jazzy に含まれる）、BehaviorTree.CPP v4（4.6 以降で確認）。

まとめて用意して動かすなら（Ubuntu / WSL2）:

```bash
./benchmarker/scripts/run.sh                          # 例のシナリオ（examples/pick_and_place）
./benchmarker/scripts/run.sh r2/arena --timeline      # scenarios/ の下の名前。後ろのオプションは kodama-bench へ
./benchmarker/scripts/run.sh path/to/scenario.yaml    # ファイルのパスでも
./benchmarker/scripts/run.sh --list                   # 一覧
```

依存を apt で入れ、BT.CPP は ROS 2 のものを使う（無ければ `benchmarker/.deps/` にソースからビルドする。ホームディレクトリには何も置かない）。あわせて、BT.CPP の `tickOnce()` が毎 tick 呼ぶ条件変数の 0ms 待ちのコストをその環境で測って表示する。

## 入力

- **ツリー**：BT.CPP 形式の XML。`<include>` も辿る。kodama 形式への変換はツールの中で行い、両エンジンには同じツリー集合を渡す（`--dump-kodama` で変換結果を見られる）
- **型情報**：BT.CPP の `<TreeNodesModel>`。実際のノードを登録したファクトリで `BT::writeTreeNodesModelXML(factory)` を呼べば出力できる。ポートの型が分かるので、モックの葉も同じ型のポートを持つ（独自型は型ごとに別のダミー型になる）
- **シナリオ**：YAML。書き方は [examples/pick_and_place.yaml](examples/pick_and_place.yaml) を参照

| 項目 | 内容 |
| --- | --- |
| `variables` | ツリーの外から入る値（`名前: 型` か `名前: 型 = 初期値`）。kodama では `<Variable>` になる |
| `rate` / `duration` | tick の周期と長さ |
| `clock` | `virtual`（既定）: 仮想時計。90 秒の試合も一瞬で回り、毎回同じ結果になる。`real`: 実時間で回し、周期のずれ（ジッタ）も測る |
| `engines` | `kodama`・`btcpp`（`tickOnce`）・`btcpp-exact`（`tickExactlyOnce`） |
| `inputs` | `at` の時刻に `set` の値を書き込む |
| `nodes` | 葉のふるまい。上から順に当てはめ、先に書いた項目が優先される |
| `thresholds` | 合否の条件。満たさなければ終了コード 1 |

葉のふるまい：

| 項目 | 意味 |
| --- | --- |
| `running: 300ms` / `running: 3 ticks` | その間 Running を返す |
| `until: "式"` | 式が真になるまで Running。式は kodama の式言語で、入力ポート名と `variables` の名前を使える。`timeout` を過ぎたら Failure |
| `then: failure` | 終わったときの結果（既定 Success） |
| `outputs: { id: [1, 2, 3] }` | 終わるたびに出力ポートへ書く値。列なら呼ばれるたびに次の値 |
| `cost: 3us` | 毎 tick の処理時間の模擬（busy wait）。ツリーとノードのどちらが支配的かを見る |

しきい値：`tick_mean`・`tick_p50`・`tick_p90`・`tick_p99`・`tick_p999`・`tick_max`・`jitter_p99`・`coverage`（`kodama.tick_p99` のようにエンジンを指定できる）、`reached`（到達しなければならない SubTree・ノード種別）、`trace_match`（全エンジンで葉が同じ順に tick されたか）。

## 出力

- tick 時間の分布、ツリーの構築時間
- カバレッジ（一度でも実行されたノードの割合）と、`--unreached` で一度も実行されなかった葉
- 葉が tick された順番がエンジン間で一致したか。違えば最初に食い違った位置
- `--timeline`：実行中の SubTree が変わった時刻（どこで何秒過ごしたか）

## 例

- `examples/pick_and_place.yaml`：小さなピック＆プレース
- `scenarios/r2/`：実際に使われた R2 のツリー（別リポジトリ。`R2_ROOT` で場所を渡す）

シナリオのパスには `${環境変数}` を書ける。

## 注意

- 1 回の tick の中で葉が 100 万回 tick されたら、tick が返らない（同期ノードを囲む `Repeat -1` など）とみなして、場所を出して止める

- 仮想時計では、BT.CPP の `Delay`・`Timeout`・`Sleep`（タイマースレッドで動く）を同期版に差し替える。実時間（`clock: real`）では BT.CPP 本来の実装のまま
- BT.CPP の `tickOnce()` は、ツリーが Running の間、毎 tick 起床シグナルを 0ms 待つ（条件変数のシステムコール）。このコストは環境に強く依存する（システムコールが遅いサンドボックスでは数十 µs）。ツリーの処理だけを比べるなら `btcpp-exact` も並べる
- `btcpp-exact`（`tickExactlyOnce`）は、`Repeat` の子が 1 tick で終わったときに次の周回を次の tick に回す（`tickOnce` は同じ tick のうちに続ける）。そのため葉の順番は同じでもタイミングがずれることがあり、`trace_match` の合否には含めない
- 変換で吸収する BT.CPP との差（空の出力ポートは省く、`0u` のような接尾辞は外す）は、実行時に `note` として表示する
