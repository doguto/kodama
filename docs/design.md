# kodama 設計メモ

2026-12-01 時点（`kodama/include/kodama/kodama.hpp` 約690行）の設計と実装のまとめ。

## 目的と前提

- 汎用的なロボット向けの Behavior Tree。BehaviorTree.CPP（以下 BT.CPP）との互換性は考えない
- 実行環境は Linux PC + ROS 2 Jazzy（Ubuntu 24.04 / GCC 13）。C++20
- 1 tick のコストを、制御周期（〜1kHz）に対して無視できる大きさにする
- Groot2 互換は捨てる。可視化は自前で用意する

### BT.CPP で遅かったところと、kodama での対応

BT.CPP 4.11.1 を実測して分かったボトルネックと、それぞれの対応。

| BT.CPP の問題 | 実測 | kodama での対応 |
| --- | --- | --- |
| ノードごとの固定費（時刻取得4回・mutex 約5回・状態変化の通知） | 空ノードで約180ns/tick | ノードを配列に平らに並べ、switch で実行する。ノードごとの mutex・時刻取得・通知はなし |
| Reactive 系が毎 tick 全部の条件を評価し直す | 条件256個で約200倍 | Blackboard の変更を起点に、変わったときだけ評価し直す |
| `getInput` が毎回ポートを解決し、リテラルを毎 tick パースする | リテラル読みで毎回ヒープ確保 | ポートは生成時に解決し、リテラルは生成時に1回だけ変換する |
| `Timeout`・`Delay`・`Sleep` がノード1個ごとにスレッドを持つ | `Timeout` 約7.6μs/tick | スレッドを使わず、時刻の比較だけで動かす |

## 全体像

```mermaid
flowchart LR
  subgraph other["他スレッド（ROS コールバックなど）"]
    cb[センサのコールバック]
  end
  subgraph tickthread["tick スレッド（1本）"]
    inbox[(inbox)]
    tick["Tree::tick()"]
    exec["exec(0)<br/>switch で再帰実行"]
    leaves["Leaf::tick()<br/>ユーザー実装"]
    bb[(Blackboard<br/>型付きスロット)]
    dirty[["dirty フラグ<br/>Reactive ノードごと"]]
  end
  cb -- "post(f)" --> inbox
  cb -- "wake()" --> tick
  inbox -- "tick の先頭で反映" --> bb
  tick --> exec --> leaves
  leaves -- "In&lt;T&gt; でポインタ参照" --> bb
  leaves -- "Out&lt;T&gt;::set()" --> bb
  bb -- "bump(): 依存する Reactive に印" --> dirty
  dirty -- "印がなければ条件を飛ばす" --> exec
```

## データ構造

### ツリー

ツリーは行きがけ順（pre-order）に並べた配列で持つ。ポインタでつないだノードオブジェクトは使わない。

```cpp
struct Node {
  Kind kind;       // 制御ノードの種類、または Leaf
  uint32_t end;    // この部分木の最後のノードの次の添字
  uint32_t leaf;   // Leaf のとき leaves_ の添字
  int32_t param;   // Timeout の msec、Repeat の回数など
  int32_t param2;  // Parallel の失敗しきい値
};
```

- ノード `i` の最初の子は `i + 1`、子 `c` の次の兄弟は `nodes_[c].end`。部分木の範囲が `[i, end)` で表せる
- 実行時の状態は、ノードの種類と分けて別の配列に持つ（Struct of Arrays）

| 配列 | 中身 |
| --- | --- |
| `status_` | 各ノードの直近の状態。実質的に意味を持つのは Running かどうか |
| `cursor_` | 制御ノードが再開する子の添字（0 = なし）。ルートは添字0なので、子の添字と衝突しない |
| `loop_count_` | Repeat・Retry が完了させた回数 |
| `delay_done_` | Delay の待ち時間が終わったか |
| `deadline_` | Timeout・Delay の期限 |
| `dirty_` / `prefix_end_` | Reactive の差分評価用（後述） |
| `memo_*` | 純粋な葉ノードのキャッシュ（後述） |

- 葉ノード（ユーザー実装）だけは `std::unique_ptr<Leaf>` の配列で持ち、`tick()` は仮想関数で呼ぶ
- ノード名（`names_`）はデバッグ・可視化用。実行時には使わない

### 構築 API

`Tree::begin(kind, param, param2, name)` → 子を追加 → `Tree::end()`、葉は `Tree::leaf(registry, id, attrs)`、最後に `Tree::finalize()`。定義ファイルのローダーや、将来のコード生成もこの API の上に乗せる。

構築時に検出するエラー（すべて `kodama::Error` を投げる）：

- 登録されていないノード種別
- デコレータの子が1個でない、制御ノードに子がない
- `begin` と `end` の対応が崩れている、ツリーが空
- ポートの不足、Blackboard の型の不一致、リテラルの変換失敗（次節）

## Blackboard とポート

### スロット

```cpp
struct SlotBase {
  uint32_t version;                 // 書き込むたびに +1
  const std::type_info* type;
  std::vector<uint8_t*> watchers;   // 依存する Reactive ノードの dirty フラグ
  void bump();                      // version++ と watchers への印付け
};
template <class T> struct Slot : SlotBase { T value; };
```

- Blackboard はキー名 → スロットの表を持つが、**名前で引くのは構築時だけ**。実行時はスロットへのポインタを直接使う
- 同じキーを別の型で使うと構築時にエラー
- `Blackboard::set(key, v)` は実行時にも使えるが、毎回ハッシュ検索が走る。頻繁に書くなら `slot<T>(key)` でポインタを取っておく

### ポート

| 型 | 中身 | 読み書き |
| --- | --- | --- |
| `In<T>` | `const Slot<T>*` | `*in`、`in->`、`in.get()`。ポインタを1回たどるだけ |
| `Out<T>` | `Slot<T>*` | `set(v)` で書いて `bump()`。`ref()` で直接いじったら `touch()` |

ポートは葉ノードのコンストラクタで `Binder` から受け取る。

```cpp
struct Approach : Leaf {
  In<double> speed; Out<int> count;
  Approach(Binder& b) : speed(b.in<double>("speed", 0.5)), count(b.out<int>("count")) {}
};
```

属性値の解釈：

| 属性値 | 意味 |
| --- | --- |
| `"{key}"` | Blackboard の `key` を参照する |
| それ以外 | リテラル。構築時に `parse_value<T>` で変換し、名前のないスロットに入れる |
| 属性なし | `in()` の第2引数のデフォルト値。デフォルトもなければ構築時にエラー |

- `parse_value<T>` は `std::string`・`bool`・数値型（`std::from_chars`）に対応。独自型は `kodama::Parse<T>::from(std::string_view)` を特殊化する
- 出力ポートは `{key}` 必須

## 実行モデル

### tick の流れ

1. `drain_inbox()`：他スレッドから `post()` された変更を適用する。空なら atomic を1回読むだけ
2. `ctx_.new_tick()`：tick 番号を進め、時刻のキャッシュを無効にする
3. `exec(0)`：ルートから switch で再帰的に実行する
4. ルートが完了（Success / Failure）したら、ルートの状態を Idle に戻す

`tick()` は `finalize()` の後に呼ぶ必要がある（チェックはしていない）。

### 時刻

`Ctx::now()` は、その tick で最初に呼ばれたときだけ `steady_clock::now()` を呼び、以降はキャッシュを返す。時刻を使うノードがなければ、時刻取得は0回。

### 制御ノード

| Kind | 動作 |
| --- | --- |
| `Sequence` | 子を順に実行。Running なら次の tick はその子から再開。Failure で終了し、次回は先頭から |
| `SequenceWithMemory` | Sequence と同じ。ただし Failure の後も、失敗した子から再開する |
| `Fallback` | Sequence の Success と Failure を入れ替えたもの |
| `ReactiveSequence` / `ReactiveFallback` | 毎 tick 先頭から評価し直す。実行中の子が変わったら前の子を halt、途中で止まったら実行中の子を halt。差分評価あり（後述） |
| `Parallel` | 全部の子を tick する。完了した子は次から tick しない。成功数が `param`、失敗数が `param2` に達したら残りを halt して終了 |
| `Inverter` / `ForceSuccess` / `ForceFailure` | 結果を反転・固定する。Running はそのまま |
| `KeepRunningUntilFailure` | 子が Success なら Running を返し続ける。Failure で終了 |
| `Repeat` / `Retry` | 1回の tick の中で、子が Running を返すか規定回数に達するまでループする。`-1` で無限 |
| `Timeout` | 入ったときに期限を決める。子が Running のまま期限を過ぎたら、子を halt して Failure |
| `Delay` | `param` ミリ秒のあいだ Running を返してから、子を実行する |

`Parallel` のしきい値は、正の値ならその数、負の値なら「子の数 + 値 + 1」（`-1` で全部）、0 なら成功は全部・失敗は1。

### halt

`halt_node(i)` は、状態が Running のノードだけをたどる。葉なら `Leaf::halt()` を呼び、制御ノードなら子を再帰的に halt して `cursor_` を戻す。Running でないノードは Idle にするだけ。

### Reactive の差分評価

ここが BT.CPP との一番大きな違い。

1. `finalize()` のとき、各 Reactive ノードについて「先頭から連続する、純粋な葉ノードの子」（ガード部分）を求め、その終わりを `prefix_end_` に記録する
2. ガード部分の葉が読むスロットすべての `watchers` に、その Reactive ノードの `dirty_` フラグを登録する
3. スロットに書き込む（`bump()`）と、依存する Reactive ノードに印が付く
4. Reactive ノードは、**印がなく**、かつ**前回すでにガード部分を通過して実行中の子がある**とき、ガード部分を飛ばして `prefix_end_` から評価を始める
5. 評価を始める前に印を消す。tick の途中でアクションがガードの入力を書き換えても、次の tick には必ず評価し直される

ガード部分は純粋（入力だけで結果が決まる）なので、入力が変わっていなければ前回と同じ結果、つまり全部「通過」になる。だから飛ばしても結果は変わらない。

ガードより後ろにある純粋でない条件は、毎 tick 評価する。

### 純粋な葉ノードのキャッシュ

`Binder::set_pure()`（またはコンストラクタで `pure = true`）を宣言した葉は、入力スロットの `version` を前回と比べ、変わっていなければ `tick()` を呼ばずに前回の結果を返す。

- 純粋な葉は Running を返してはいけない（デバッグビルドの assert のみ）
- 外部状態（ROS のトピックなど）を直接読む条件を純粋と宣言すると、古い結果を返し続ける。外部の値はいったん Blackboard に書いてから読む

## スレッドモデル

- tick を回すのは1スレッドだけ。Blackboard もスロットも、tick スレッド以外から直接触ってはいけない
- 他スレッドからは `Tree::post(f)` で「Blackboard への変更」を送る。次の tick の先頭で、tick スレッド上で実行される
- `Tree::wake()` で、`Tree::sleep(d)` で待っているループを即座に起こす

```cpp
// ROS コールバック（別スレッド）
tree.post([v](Blackboard& bb) { bb.set("target_visible", v); });
tree.wake();

// メインループ
while (rclcpp::ok()) {
  tree.tick();
  tree.sleep(10ms);  // wake() で即座に起きる
}
```

## 可視化のフック

`Tree::set_tracer(Tracer*)` を設定すると、状態が変わったノードについてだけ `on_status(node, prev, now, ctx)` が呼ばれる。未設定ならポインタの null チェック1回だけ。`Tree::names()` と `Tree::status(i)` で、ノード名と現在の状態を引ける。

## 性能（2026-12-01）

クラウド VM（2 vCPU）で、BT.CPP 4.11.1 と同じバイナリ内で計測。全結果は `bench/results/latest.csv`（PR #1 で `bench/` に移動）。

| ケース | BT.CPP | kodama |
| --- | --- | --- |
| Noop 1個 | 176 ns | 5 ns |
| Sequence + Noop×1024 | 172 μs | 5.6 μs |
| ReactiveSequence 純粋な条件×256 | 65 μs | 10 ns |
| ReactiveSequence 純粋でない条件×256 | 74 μs | 1.2 μs |
| 典型的なロボットのツリー 67ノード p50 / p99 / p99.9 | 8.2 / 22.7 / 40.5 μs | 57 / 210 / 411 ns |

ノード1個あたりは約5〜8ns。1 tick の最低コストは数 ns（時刻を使わない場合）。

## 既知の制約・未実装

### 未実装

- SubTree、`Switch`・`IfThenElse`・`WhileDoElse`
- スクリプト言語、Pre/Post 条件（`_skipIf` など）
- ツリー定義ファイル（開発ビルド）と、定義ファイルからの C++ 生成（本番ビルド）
- ROS 2 連携（`kodama_ros`）
- `Tracer` の実装と可視化 UI

### 実装上の制約

- 葉ノードの `tick()` が例外を投げると、そのまま `Tree::tick()` の外へ伝わる。どのノードで起きたかの情報は付かず、状態の整合性も保証しない
- 完了した制御ノードの子の `status_` は、次に入るまで前回の値のまま残る。意味を持つのは Running かどうかだけなので動作には影響しないが、Tracer で見ると古い値が見える
- `Parallel` は毎 tick 子の数を数え直している
- `post()` は `std::function` を使うので、送るたびにヒープ確保が起こりうる（tick スレッド側では起きない）
- 1つの Blackboard を複数のツリーで共有できる。ツリーを破棄すると、登録した `watchers` は外れる
- `Tree` はコピーもムーブもできない（mutex を持つため）
