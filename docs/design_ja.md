# 設計

[English](design.md) | 日本語

kodama のアーキテクチャの概要.

## 目的と前提

- 汎用的なロボット向け Behavior Tree. BehaviorTree.CPP（以下 BT.CPP）との互換性は対象外
- 実行環境は Linux PC + ROS 2 Jazzy（Ubuntu 24.04 / GCC 13）. C++20
- 1 tick のコストを制御周期（〜1kHz）に対して無視できる大きさに
- Groot2 非互換. 可視化は独自に用意

### BT.CPP のボトルネックと kodama での対応

BT.CPP 4.11.1 の実測で判明したボトルネックと対応.

| BT.CPP の問題 | 実測 | kodama での対応 |
| --- | --- | --- |
| ノード毎の固定費（時刻取得4回・mutex 約5回・状態変化の通知） | 空ノードで約180ns/tick | ノードの tick は仮想関数1回. ノード毎の mutex・時刻取得・状態変化の通知なし |
| Reactive 系が毎 tick 全条件をノードとして再評価 | 条件256個で約200倍 | Reactive 系は廃止し、毎 tick 確認する条件は `While` の式に集約. 条件はコンパイル済みの式の木で評価 |
| `getInput` が毎回ポートを解決し、リテラルを毎 tick パース | リテラル読み込みで毎回ヒープ確保 | ポートは生成時に解決し、リテラルは生成時に1回だけ変換 |
| `Timeout`・`Delay`・`Sleep` がノード毎にスレッドを保持 | `Timeout` 約7.6μs/tick | スレッドを使わず時刻の比較のみ |
| 毎 tick ルートから実行中のノードまで走査 | 深さ200で約24μs/tick | 実行中のノードを strand に積み、次の tick は先端から再開 |

## 全体像

```mermaid
flowchart LR
  subgraph other["他スレッド（ROS コールバックなど）"]
    sensor_callback[センサのコールバック]
  end
  subgraph tickthread["tick スレッド（1本）"]
    inbox[(inbox)]
    tick["Tree::tick()"]
    strand["Strand::tick<br/>先端から再開"]
    nodes["Node<br/>tick / next / halt"]
    actions["Action::on_start() / on_tick() / on_halt()<br/>ユーザー実装"]
    conditions["Condition::evaluate()<br/>If / While などの式の中"]
    blackboard[(Blackboard<br/>型付きスロット)]
  end
  sensor_callback -- "post&lt;T&gt;(key, value)" --> inbox
  sensor_callback -- "wake()" --> tick
  inbox -- "tick の先頭で反映" --> blackboard
  tick --> strand --> nodes
  nodes --> actions
  nodes --> conditions
  actions -- "In&lt;T&gt; でポインタ参照 / Out&lt;T&gt;::set()" --> blackboard
  conditions -- "In&lt;T&gt; でポインタ参照" --> blackboard
```

## 層構成

コアは静的ライブラリ `libkodama`. 公開ヘッダは `include/kodama/`（API ではない部品は `include/kodama/detail/`）、実装と内部ヘッダは `src/`. 依存は下から上への一方向.

```mermaid
flowchart BT
  core["core<br/>Status・Error・parse"]
  blackboard["blackboard<br/>Slot・Blackboard"]
  component["component<br/>Component・In / Out・Context・Condition"]
  runtime["runtime<br/>Node・Strand・Tree・Inbox・Waker<br/>Action・Decorator・Control"]
  script["script<br/>パーサ・意味解析・コンパイル"]
  builtin["builtin<br/>組み込みの制御ノード・Action"]
  builder["builder<br/>TreeBuilder・Analyzer・Optimizer・Generator・XML パーサ"]
  blackboard --> core
  component --> blackboard
  runtime --> component
  script --> blackboard
  builtin --> runtime
  builtin --> script
  builder --> builtin
```

- **component**: ポートの宣言と、式の中で呼ぶ `Condition`. 実行の仕組みに非依存
- **runtime**: strand に積まれて実行されるもの（`Node`・`Action`・`Decorator`・`Control`）と、それを動かす `Strand`・`Tree`
- **builtin**: 組み込みノード. runtime の上の実装で、使うのは builder のみ
- **builder**: 定義ファイルから `Tree` を生成. 中間表現は builder 内部のみで、実行時には残らない

層の境界は「strand 上で実行されるか」. そのため `Condition` は component、`Action` は runtime.

## 構築と実行の分離

定義ファイルの解析・検査・最適化・葉の生成・ポートの解決は、すべて `TreeBuilder::build` で完了. tick 中には名前の検索・型の検査・ヒープ確保・エラーが発生しない.

```mermaid
flowchart LR
  x["trees.xml"] --> p["XML パーサ"] --> a["Analyzer<br/>SubTree 展開・検査・型推論"] --> o["Optimizer"] --> g["Generator"] --> t["Tree"]
```

- 各段階は [build_pipeline_ja.md](build_pipeline_ja.md)、最適化は [optimization_ja.md](optimization_ja.md)
- 構築は起動時に1回のみ（38ノードのツリーで約 0.2 ms）. C++ コード生成による事前ビルドは tick 性能に差がなく未採用
- 定義の読み直しは `build` の再呼び出しと `Tree` の差し替え. タイミングはアプリ側で決定（実行中の自動切り替えは実機で危険なため）
- `kodama_check_trees()` で、ビルド時に定義ファイルの構文・構造・スクリプトを検査

### ツリーの静的な型付け

各ツリーは自身のキーだけで閉じ、他のツリーの中身を見ずに全キーの型を確定. 型はポート・`<Variable>`・スクリプトの代入から推論. SubTree の呼び出し側は呼び出し先のシグネチャ（キーの型と書き込みの有無）のみで引数を検査.

- 型の誤りは構築時に定義ファイルの位置付きで検出
- 実行時は型が確定済みのため、Blackboard の値はキャストなしでポインタ経由で参照
- SubTree は構築時に展開. 実行系は SubTree に非依存

## 葉: Action・SyncAction・Condition

| | `Action` | `SyncAction` | `Condition` |
| --- | --- | --- | --- |
| 記述場所 | XML の要素 | XML の要素 | `If`・`While` などの式の中 |
| フック | `on_start`・`on_tick`・`on_halt` | `NodeResult tick()`（`done()` で終わる） | `bool evaluate()` |
| Running | 返せる | 返さない | 返さない |
| strand | 積む | 積んですぐ外す | 積まない |
| 1 tick に1つの制限 | 対象 | 対象外 | 対象外 |

`SyncAction` は Decorator・Control と同じく `tick()` を書き、`done(Status::Success)` か `done(Status::Failure)` で終わる. センサ値の読み込みや目標の計算など、Running にならず止める必要もない処理に使う. strand に残らないため、`enable_check()` による見張りは使えない.

条件を木のノードではなく式の中の呼び出しにすることで、毎 tick の条件確認がノードの出入りなしの関数呼び出しの列になる. Optimizer は式に副作用がない前提で畳み込むため、Condition に副作用を持たせないこと.

## Blackboard とポート

- Blackboard はキー名 → 型付きスロットの表. 名前での検索は構築時のみ
- ポート `In<T>` / `Out<T>` はスロットへのポインタ1つ. 読み込みはポインタを1回たどるのみ
- リテラルは構築時に1回だけ変換し、名前のないスロットに格納
- 未作成のキーのスロットは構築時に1つの領域へまとめて確保

## 実行モデル

### strand

実行中のノードを **strand**（ルート側が先頭の stack）に積み、次の tick は先端から再開. Running 継続中のコストは「経路上の監視ノードの数 + 先端の tick」で、ツリーの深さに非依存.

- ノードは `tick()`・`next(Status)`・`halt()` を持ち、戻り値は「子を積む」「Running で留まる」「Status で終了」のいずれか. 再帰呼び出しはなく、strand の積み下ろしのループで実行
- 毎 tick 確認が必要なノード（`Timeout`・`While`）は、先端より先に根に近い順で確認. 終了ならその上を halt
- `Parallel` は子毎に別の strand を保持
- strand の容量はツリーの最大深さで固定. tick 中のヒープ確保なし
- ノードは `Tree` の単一領域に前順で配置し、親子をメモリ上でも近くに

### 1 tick に Action は1つ

1本の strand で `tick()` する Action は 1 tick に1つまで. 1 tick を制御周期1回分として扱い、tick 毎の仕事量を揃えるため. 2つめの Action は積むだけで、次の tick に開始. すぐ終わる `SyncAction`（`AlwaysSuccess`・`AlwaysFailure` を含む）・`Script`・最適化でできた定数は数えず、同じ tick の中で続けて実行.

### 時刻

`Context::now()` は tick 中の最初の呼び出し時のみ時刻を取得し、以降はキャッシュ. `Timeout`・`Delay` はスレッドを使わず時刻の比較のみ.

### 実行方式の比較

現在の実行系の前に、旧実行系で4方式を比較した記録（2026-12-02、`bench/results/2026-12-02_engine_comparison.csv`）. 旧実行系での採用は「混合」. 現在の実行系は初めて入る部分も再帰せず strand に積む、「ストランド」に近い方式.

| 方式 | 内容 | 結果 |
| --- | --- | --- |
| 再帰 | 毎 tick ルートから再帰 | 即座に終わるツリーは最速. Running 中も深さに比例（深さ200で約1.5μs） |
| SuperNode | Reactive・Timeout・Parallel がそれぞれスタックを持ち、その間のみ再帰 | Parallel は最速. チェックポイントが多いと低速（100個で約1.2μs）. 即座に終わるツリーは再帰の約3倍低速 |
| ストランド | 経路を1本のスタックで保持し、チェックポイントは目印. 初めて入る部分もスタック操作 | Running 中はほぼ最速. 即座に終わるツリーは再帰の約3倍低速 |
| 混合 | 初めて入る部分は再帰、Running なら経路を記録してストランドで再開 | 即座に終わるツリーは再帰並み（+5〜10%）、Running 中はストランド並み（深さ200で約7ns） |

## スレッドモデル

- tick を実行するのは1スレッドのみ. Blackboard に tick スレッド以外から直接触れることは禁止
- 他スレッドからは `Tree::post<T>(key, value)` で書き込みを送信し、次の tick の先頭で反映. 受付の `Inbox` はロックなし（送信側 lock-free、tick 側 wait-free）
- `Tree::wake()` で `Tree::sleep(duration)` 中のループを即座に起床

## 性能

[`bench/README_ja.md`](../bench/README_ja.md).

## 既知の制約・未実装

### 未実装

- `WhileDoElse`
- Pre/Post 条件の属性（`_skipIf` など）. `If`・`While` で代用
- 制御ノードのパラメータ（`milliseconds` など）は整数リテラルのみ
- ROS 2 連携（`kodama_ros`）
- 可視化

### 実装上の制約

- Action・Condition が投げた例外は、そのまま `Tree::tick()` の外へ伝播. 状態の整合性は保証しない
- `post()` は送信毎にヒープ確保1回
- `Tree` はコピー・ムーブ不可. 持ち回す場合は `std::unique_ptr<Tree>`
