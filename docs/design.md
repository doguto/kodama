# kodama 設計メモ

2026-12-07 時点の設計と実装のまとめ。

## 目的と前提

- 汎用的なロボット向けの Behavior Tree。BehaviorTree.CPP（以下 BT.CPP）との互換性は考えない
- 実行環境は Linux PC + ROS 2 Jazzy（Ubuntu 24.04 / GCC 13）。C++20
- 1 tick のコストを、制御周期（〜1kHz）に対して無視できる大きさにする
- Groot2 互換は捨てる。可視化は自前で用意する

### BT.CPP で遅かったところと、kodama での対応

BT.CPP 4.11.1 を実測して分かったボトルネックと、それぞれの対応。

| BT.CPP の問題 | 実測 | kodama での対応 |
| --- | --- | --- |
| ノードごとの固定費（時刻取得4回・mutex 約5回・状態変化の通知） | 空ノードで約180ns/tick | ノードの tick は仮想関数1回。ノードごとの mutex・時刻取得・状態変化の通知はない |
| Reactive 系が毎 tick 全部の条件をノードとして評価し直す | 条件256個で約200倍 | Reactive 系はなくし、毎 tick 確かめる条件は `While` の式にまとめる。条件はノードとして出入りせず、コンパイルした式の木で評価する |
| `getInput` が毎回ポートを解決し、リテラルを毎 tick パースする | リテラル読みで毎回ヒープ確保 | ポートは生成時に解決し、リテラルは生成時に1回だけ変換する |
| `Timeout`・`Delay`・`Sleep` がノード1個ごとにスレッドを持つ | `Timeout` 約7.6μs/tick | スレッドを使わず、時刻の比較だけで動かす |
| 毎 tick ルートから実行中のノードまでたどる | 深さ200で約24μs/tick | 実行中のノードを strand に積み、次の tick はその先端から再開する |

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

## 構成と責務

コアは静的ライブラリ（`libkodama`）。公開ヘッダは `include/kodama/`（そのうち `Tree` のインラインの `tick` やユーザーが継承するクラスから使うだけで API ではない部分は `include/kodama/detail/`）、実装と内部ヘッダ（XML パーサ・式言語・構築の各段階・組み込みのノード）は `src/` に置く。依存は下から上への一方向で、下の層は上の層を知らない。`src/` にしかない内部のものは、ディレクトリと同じ名前空間（`kodama::builder`・`kodama::script`・`kodama::builtin`）に置く。

層は「strand の上で実行されるか」で分ける。ポートを持つことと、strand に積まれて動くことは別の話なので、`Condition` は component に、`Action`・`Decorator`・`Control` は runtime に置く。

```mermaid
flowchart BT
  core["core<br/>Status・Error・parse"]
  blackboard["blackboard<br/>Slot・Blackboard"]
  component["component<br/>Component・In / Out・Context・Condition"]
  runtime["runtime<br/>Node・Strand・Tree・Inbox・Waker<br/>Action・Decorator・Control"]
  script["script<br/>パーサ・意味解析・コンパイル"]
  builtin["builtin<br/>組み込みの制御ノード・Action"]
  builder["builder<br/>TreeBuilder・catalog・Kind<br/>Analyzer・Optimizer・Generator・XML パーサ"]
  blackboard --> core
  component --> blackboard
  runtime --> component
  script --> blackboard
  builtin --> runtime
  builtin --> script
  builder --> builtin
```

- **component**：ユーザーが書くものの部品。ポートの宣言と、式の中で呼ぶ `Condition`。実行の仕組み（strand・tick の順序）を知らない
- **runtime**：strand に積まれて実行されるもの。約束事の `Node`（`tick`・`next`・`halt`）と、それを動かす `Strand`・`Tree`。ユーザーと組み込みのノードが継承する `Action`・`Decorator`・`Control` も `Node` なのでここに置く
- **builtin**：組み込みのノード。runtime の約束事（`Node`・`Action`）の上に作った実装で、条件は script の式の木で持つ。基盤の runtime はこれを知らず、使うのは builder だけ
- **builder**：定義ファイルから `Tree` を作る。ノードの種類 `Kind` や平らにした木は builder の中だけで使い、実行時には残らない

| ファイル | 責務 |
| --- | --- |
| `core/status.hpp` | `Status`・`Clock`・`Error` |
| `core/parse.hpp` | 文字列から値への変換（`parse_value`、独自型用の `Parse<T>`） |
| `core/location.hpp` | 定義ファイルの中の位置 `Location`（行・列） |
| `blackboard/slot.hpp` | 値1つぶんの箱（値・version）と、型ごとの操作の表 `SlotType` |
| `blackboard/blackboard.hpp` | キー名 → スロットの表。名前で引くのは構築時だけ |
| `component/component.hpp` | ポートを持つものの基底 `Component`（Generator が設定する `Context` へのポインタだけを持ち、`context()` で読む）と、ポートの宣言 `PortDeclaration` |
| `component/port.hpp` | `In<T>`・`Out<T>`（スロットへのポインタ）。作られるときに、builder が立てた受け皿へ自分を宣言する |
| `component/context.hpp` | `Context`（tick 番号、遅延取得の時刻） |
| `component/condition.hpp` | 式の中で呼ぶ条件 `Condition : Component`（`evaluate`）。strand には積まないので `Node` ではない |
| `src/component/port_declaration_scope.hpp` | builder が `Component` を作る間だけ立てる、ポートの宣言の受け皿 `PortDeclarationScope` |
| `runtime/node.hpp` | strand に積まれるものの基底 `Node : Component`（`tick`・`next`・`halt`・`check`）と `NodeResult`。`check()` を使うノードは `enable_check()` で、Action の枠を使うノードは `detail::UsesActionSlot` を渡して作る。2つのフラグは `Strand` だけが読む |
| `detail/runtime/action_slot.hpp` | Action の枠を使わせるための鍵 `UsesActionSlot`。`Action` と Parallel だけが渡す |
| `runtime/action.hpp` | XML の要素として書く葉 `Action : Node`（`on_start`・`on_tick`・`on_halt`） |
| `runtime/decorator.hpp` | 子を1つ持つノードの基底 `Decorator : Node`（`enter_child`）。組み込みのデコレータも継承する |
| `runtime/control.hpp` | 子を1つ以上持つノードの基底 `Control : Node`（`child_count`・`enter_child`）。組み込みの制御ノードも継承する |
| `detail/runtime/strand.hpp` | 実行中のノードの stack で、実行の本体 `Strand`（検査・先端の再開・積み下ろし・halt） |
| `detail/runtime/inbox.hpp` | 他スレッドからの変更の受付 `Inbox` |
| `detail/runtime/waker.hpp` | `sleep` / `wake` の `Waker` |
| `src/builtin/` | 組み込みのノード。制御ノード（`SequenceNode`・`FallbackNode`・`ParallelNode`・`WhileNode` など）と、登録不要の Action（`AlwaysSuccessAction`：`AlwaysSuccess`、`AlwaysFailureAction`：`AlwaysFailure`、`SleepAction`：`Sleep`・`Wait`）と、Action の枠を使わない `ScriptAction`・`ConstantAction`。どれも `Action`・`Decorator`・`Control` のどれかを継承する。1クラス1ファイル |
| `tree.hpp` | `Tree`：実行時ノードの配列・Blackboard・メインの `Strand` を持つ実行インスタンス。上の部品を束ねる窓口 |
| `tree_builder.hpp` | `TreeBuilder`：Action・独自デコレータ・独自の制御ノード・Condition の登録と、定義ファイルから `Tree` を作る入口 |
| `src/builder/parser/xml.hpp` | 定義ファイル用の XML パーサ（要素・属性・コメントだけ。位置付きエラー） |
| `src/builder/tree_builder.cpp` | `TreeBuilder` の実装。XML の読み込み → Analyzer → Optimizer → Generator の順に呼ぶ |
| `src/builder/kind.hpp` | ノードの種類 `Kind` と、種類ごとの分類（デコレータ・Parallel）、Parallel のしきい値の読み方 |
| `src/builder/ir.hpp` | Analyzer・Optimizer・Generator の間で渡す中間表現 |
| `src/builder/ir_dump.hpp` | `TreeBuilder::dump_ir` が使う、IR を人が読む文字列にする関数 |
| `src/builder/catalog.hpp` | 登録された種別 → 生成関数・分類（Action・Decorator・Control・Condition）・ポートの一覧の `NodeCatalog`。登録不要の Action を入れる `add_builtin_actions` |
| `src/builder/analyzer/` | 意味解析：SubTree の展開とキーの付け替え、ポートと型の検査、型推論。入口は `analyzer.hpp` |
| `src/builder/optimizer/` | 最適化：ノードの種類ごとの組み立て直し（入れ子の平坦化・不要なノードの除去・定数の畳み込み）と、スロットの配置。詳細は [optimization.md](optimization.md) |
| `src/builder/generator/` | 平坦化（`flat_tree.hpp`）、スロットの確保、種類ごとの実行時ノードの生成とポートの接続、スクリプトのコンパイル |
| `src/script/ast.hpp` | 式言語の AST（位置付き）と型 |
| `src/script/lexer.hpp` | 字句解析。XML 属性の中の位置までエラーに出す |
| `src/script/parser.hpp` | 構文解析 |
| `src/script/check.hpp` | 意味解析：代入からの型推論と型検査 |
| `src/script/evaluation.hpp` | 型の決まった式の木（評価）のインターフェース。実行時のノードはこれだけを使う |
| `src/script/compiler.hpp` | 型の決まった式の木へのコンパイル（`compile_condition`・`compile_script`） |
| `src/script/slot_kind.hpp` | スクリプトから使えるスロットの C++ 型 `SlotKind` |

### 定義とインスタンス

- **定義**：定義ファイルを解析した IR（`ir::Tree`）。builder の中だけで使い、`Tree` には残らない
- **`Tree`**（インスタンス）：Blackboard・前順に並べた実行時ノード・最長チェーン（strand の容量）・メインの `Strand` を持つ。実行時ノード（組み込み・Action・独自デコレータ・独自の制御ノード）と式の中の Condition は、`Tree` が持つ 1 つの領域（`node_memory_`）に前順で置く。tick で上り下りする親子がメモリ上でも近くなり、ヒープの散らかり具合で配置が変わらない。登録した型は `ComponentFactory` が大きさとアラインメントを持ち、builder が用意した場所に作る。`TreeBuilder::build` で作り、1つの `TreeBuilder` から別々の Blackboard を持つインスタンスをいくつでも作れる

定義の読み直しは「`build` をもう一度呼んで、`Tree` を差し替える」で済む。

### 定義ファイル

```mermaid
flowchart LR
  x["trees.xml"] --> p["xml::parse"] --> a["Analyzer<br/>SubTree 展開・検査・型推論"] --> o["Optimizer"] --> g["Generator"] --> t["Tree"]
```

- **ツリーと変数**：ツリーは自分のキーだけで閉じ、単体で検査できる。根と SubTree に違いはなく、どのツリーも入口にできる（下の節）
- **SubTree の展開**：呼び出し先の展開済みの木を複製し、呼び出しごとの `Scope`（引数の表・`_autoremap`・非公開キーの接頭辞）で `{key}` とスクリプトの変数を書き換えて埋め込む。展開後は普通のツリーなので、実行系は SubTree を知らない。ノード名は `Approach/Copy` のように呼び出しの経路を付ける
- **最適化**：Optimizer が、実行結果を変えずに木を書き換える（SubTree の展開でできた入れ子の平坦化、`Inverter(Inverter(x))` などの除去、SubTree のリテラルの引数で決まる分岐の畳み込み）。詳細は [optimization.md](optimization.md)
- **常に実行時に読む**：読み込みから生成までは起動時に1回だけで（典型的なロボットのツリー（38ノード、Condition の呼び出し60個）で約 0.2 ms）、tick の速さには関わらない。C++ を生成する本番ビルドも試したが、tick の速さが変わらないので入れていない
- **読み直し**：ライブラリは自動では行わない。新しい `Tree` を作り、成功したら古い方を halt して差し替える。いつ読み直すかはアプリ側が決める（実行中に勝手に切り替わると実機では危ないため）
- **ビルド時の検査**：`kodama_check_trees()` が `kodama_check` で構文・構造・スクリプトを検査する。登録される種別は実行時にしか分からないので、未登録の種別（Action・独自デコレータ・独自の制御ノード・Condition）のポートは検査せず、`build` の解析で検査する
- 各段階の詳細は [build_pipeline.md](build_pipeline.md)

### ツリーと変数

```xml
<Kodama>
  <Tree id="Check">
    <Variable name="detected" type="int"/>
    <Variable name="threshold" type="int" initial_value="3"/>
    <Script code="found := detected > threshold"/>
  </Tree>

  <Tree id="Patrol">
    <Variable name="detected" type="int" initial_value="0"/>
    <SubTree id="Check" detected="{@detected}" threshold="5" found="{alert}"/>
  </Tree>
</Kodama>
```

BT.CPP はツリーごとに Blackboard を分け、SubTree の属性で親のキーとつなぐ。kodama も同じ考え方で、加えてツリーごとにキーの型を静的に確定させる。

- **ツリーのキー**：`<Variable>` で宣言したキーと、ポート・代入から型が決まったキー。`<Variable>` は `<Tree>` の先頭に 0 個以上置き、その後にノードを 1 つ置く。`<Kodama>` の直下には置けず、`<Kodama>` は属性を持たない
- **`<Variable>` が要るとき**：型を推論できないキー（外から入るだけのキーなど）と、初期値を持たせたいキーだけ
- **単体の検査**：どのツリーも他のツリーの中身を見ずに型をすべて確定させる。決まらないキーはエラー。結果をツリーのシグネチャとして持つ
  - シグネチャ：ツリーのキーごとの型と、ツリーが書き込むか。根に求めるキーの型（下の `{@key}`）。型は、ポートで決まったキーは C++ の型、`<Variable>` とスクリプトだけで決まったキーはスクリプトの型（int・float・bool・string）で照らし合わせる
  - 呼び出し側は呼び出し先のシグネチャだけを使う。ツリーは 1 回ずつ解析して結果を使い回し、呼び出し先は SubTree に当たったときに解析する。再帰呼び出しはエラー
- **SubTree の引数**：呼び出し先のキーをどこにつなぐかを、呼び出し先のキー名を属性名にして書く

| 書き方 | 意味 |
|---|---|
| `x="{y}"` | 呼び出し側のキー `y` につなぐ。`y` には呼び出し先の `x` の型が付く |
| `x="{@y}"` | 根のキー `y` につなぐ |
| `x="5"` | 定数。呼び出し先の `x` の型として読めること。呼び出し先が `x` に書き込むならエラー |
| `_autoremap="true"` | 引数に書いていないキーを、呼び出し側の同じ名前のキーにつなぐ。`_` で始まるキーは除く（BT.CPP と同じ） |
| どれでもない | 呼び出しごとの非公開キー `id#n/x`（n は呼び出し側の `<Tree>` の中での、その id の呼び出し回数） |

- 呼び出し先にないキー名を引数に書くとエラー。`<Variable>` で宣言したキーに限らず、呼び出し先のすべてのキーをつなげる
- **`@` は SubTree の引数でだけ使える**：ツリーの中身（ポート・スクリプト・Condition の呼び出しの引数・`Switch` の `variable`）で `@` を使うとエラー。中身で根を直接読むと、入口によって指すものが変わり、単体で検査できないため。根とつなぐのは呼び出し側が引数で書く
- **根に求めるキー**：`{@y}` で渡したキーは、呼び出し側のシグネチャに「根の `y` はこの型」として載り、さらに上の呼び出し側へ引き継がれる。入口を決めた時点で、入口のツリーのキーと照らし合わせる。入口にないキーは根に作る
- **初期値**：キーを持つツリーの `initial_value` を使う。非公開キーになるときは呼び出し先の初期値、呼び出し側のキーにつながるときは呼び出し側の初期値で、呼び出し先の `initial_value` は使わない
- **入口**：`build(text, id)` の `id` は必須で、どのツリーでも入口にできる。入口のツリーのキーがそのまま根の Blackboard のキーになる。`build` に渡した Blackboard にすでにあるキーとは型を照らし合わせ、値が入っていれば初期値で上書きしない
- **複数ファイル**：ツリーが単体で閉じるので、ファイルをまたいだ SubTree もシグネチャだけで検査できる。Analyzer は複数の定義ファイルを受け取り、エラーは要素のあるファイルの位置で出す。`TreeBuilder` からの読み込み方（`include` か、登録か）は未定

### Action と Condition

葉は2種類ある。どちらも `Component` を継承し、ポートを `In<T>` / `Out<T>` のメンバで宣言する。strand に積まれる `Action` は `Node` でもあり、積まれない `Condition` は `Node` ではない。

| | `Action` | `Condition` |
| --- | --- | --- |
| 登録 | `register_node<T>("Name")` | `register_condition<T>("Name")` |
| 書く場所 | XML の要素（`<MoveTo goal="{goal}"/>`） | `If`・`While`・`IfElse` の `if` とスクリプトの式の中（`IsBatteryLow(battery: battery, threshold: 0.3)`） |
| メソッド | `on_start`・`on_tick`・`on_halt` | `bool evaluate()` |
| Running | 返せる | 返さない |
| strand に積むか | 積む。1 strand・1 tick に1つだけ `tick()` する | 積まない。式を評価するノードの中で呼ぶ |

- Condition を要素として書くと、`If` か `While` の中で呼ぶよう促すエラーになる。逆に Action・独自デコレータ・独自の制御ノードを式の中で呼ぶとエラー
- 呼び出しの引数は `ポート: 値`。値はキー名か、リテラル（整数・小数・`'文字列'`・`true`・`false`。数値には `-` を付けられる）。同じポートを2回書く・ないポートを書く・デフォルト値のないポートを省くとエラー。キーの型はポートの型から決まる
- 呼び出しは bool の式なので、`!IsBatteryLow(...) && !holding` のように組み合わせられる。呼び出しごとに Condition のインスタンスを1つ作る
- Optimizer は式に副作用がないとして畳む（`IsBatteryLow(...) && false` → `false`）。Condition には副作用を持たせない

### Action のライフサイクル

`Action` には `on_start`・`on_tick`・`on_halt` の3つがある。`on_start` と `on_halt` は空のデフォルト実装を持ち、必要な Action だけが上書きする。`Node` の `tick`・`halt` は `Action` が `final` で実装していて、上書きできない。

| 呼ばれるとき | 呼ぶもの |
|---|---|
| Running でない状態から入ったとき | `on_start()` → `on_tick()` |
| Running 中の再開 | `on_tick()` |
| Running 中に外から中断されたとき | `on_halt()` |

- 開始済みかは `Action` 自身が持つ。積まれただけでまだ `tick()` されていない Action（下の「1 tick に Action は1つ」）は始まっていないので、外されても `on_halt()` は呼ばれない
- 正常終了（Success / Failure）は `on_tick` の戻り値で表し、専用のフックは持たない
- BT.CPP の `StatefulActionNode` は `onStart` が Status を返して初回の tick を兼ねる。kodama では `onStart` の中身を、準備（`on_start`）と毎回の処理（`on_tick`）に分けて移す。`onRunning` → `on_tick`、`onHalted` → `on_halt` が対応する。`tick`・`halt` を基底で `final` にし、ユーザーには別名のフックを実装させる形は BT.CPP と同じ。BT.CPP のように `SyncActionNode` / `StatefulActionNode` とクラスを分けることはしない

### 独自デコレータ・独自の制御ノード・ParallelAll・Switch・IfElse

- **独自デコレータ**（`Kind::CustomDecorator`）：組み込みのデコレータと同じく `Decorator : Node` を継承し、`tick`・`next`・`halt`（見張るなら `enable_check()` と `check`）を書く。子は `enter_child()` で親の strand に積むので、Action に数えず、組み込みと同じ tick 数で動く。子は Generator が作ったあとで設定する。XML では「登録された種別名で、子を1つ持つ要素」がデコレータになる。子を 1 tick に何度も回すことと、実行中の子を入り直させることはできない（入り直しは `While` と親の `next()` で書く）
- **独自の制御ノード**（`Kind::CustomControl`）：組み込みの制御ノードと同じく `Control : Node` を継承し、`tick`・`next`・`halt` を書く。子は `enter_child(position)` で親の strand に積むので、Action に数えない。子の一覧は Generator が作ったあとで設定する。XML では「登録された種別名で、子を1つ以上持つ要素」が制御ノードになる。子ごとの strand は持てないので、Parallel のようなノードは作れない
- **ParallelAll**：Parallel と同じ strand の持ち方で、結果だけを「全部の子が終わってから、失敗数 ≥ `max_failures` なら Failure」にする
- **Switch**：各 case の条件（`variable == case_k`）を式として持つ。case の値は変数の型に合わせて読む（`case_1="1"` は string の変数とも int の変数とも比べられる。読めなければ型エラー）。子に入るときだけ前から評価し、最初に真の case の子、なければ最後の子（default）に入る。子が Running の間は評価し直さない
- **IfElse**：`if` の条件を式として持ち、子は真のときと偽のときの 2 つ（2 つでなければエラー）。子に入るときだけ評価し、選んだ子が終わるまで評価し直さない（BT.CPP の `IfThenElse` と同じ）

### スクリプト

```mermaid
flowchart LR
  s["code / if 属性"] --> p["parse<br/>位置付き AST"] --> r["SubTree の付け替え<br/>変数名 / リテラル"] --> c["infer<br/>Analyzer"] --> g["compile_condition / compile_script<br/>Generator・スロットに解決"]
```

- **ノード**：`Script` は組み込みの葉（IR では `ir::Script`、`Kind::Script`。最適化でできた定数は `ir::Constant`、`Kind::Constant`）。`If`・`While` はデコレータ（`Kind::If`・`Kind::While`）、`IfElse`・`Switch` は制御ノードで、どれも条件の式を実行時ノードの中に持つ。条件は木のノードにならない
- **意味解析は Analyzer でツリーごとに1回**：登録時に読んだポートの型・`<Variable>`・呼び出し先のシグネチャ・Condition の呼び出しの引数を固定の種にして、代入の右辺から左辺の型を不動点まで推論し（int ← float は float に広げる）、全部の式を型検査する。決まらない変数は「何も定義していない」エラー。ポートの型と食い違う代入もここで見つかる。入口かどうかで扱いを変えない
- **SubTree**：変数名はポートと同じ規則で付け替える。リテラルが渡された変数は定数になり、そこへの代入はエラー。スクリプトの中で `@` は使えない
- **評価**：式を、型ごとのノード（`BooleanExpression`・`IntegerExpression`・`FloatExpression`・`StringExpression`）の木にして、仮想関数 `evaluate()` で評価する。スロットの C++ 型による分岐は `compile` で済ませるので、評価中に型を調べず、確保もしない。「変数 比較 変数」「変数 比較 定数」は葉ごと 1 つのノードにまとめる。`&&`・`||` は、同じ演算子の並び（`a && b && c`）を子の配列を持つ1つのノードにして、左から短絡評価する。代入は `Assignment` の列。Condition の呼び出しは、Condition のインスタンスを持つ `BooleanExpression` になる
  - スタック型の命令列を解釈する方式より、条件の評価が 2〜5 倍速かった（`a < b` で 4.4ns → 1.0ns、`battery < threshold && mode == 'auto'` で 14.7ns → 2.6ns。Windows・MinGW GCC、入力固定）
- **数値**：スロットの `int32_t`・`int64_t`・`uint32_t` は int、`float`・`double` は float として読み書きする。int の演算は 2 の補数で桁あふれし、0 除算・剰余は 0

## データ構造

### ツリー

ツリーは行きがけ順（pre-order）に並べた配列で持つ。Generator が IR を平らにして（`flatten()`）、各ノードに種類ごとの実行時ノードを1つ作り、同じ順で `Tree` に並べる。

```cpp
// builder の中だけで使う（src/builder/generator/flat_tree.hpp）
struct FlatNode {
  Kind kind;
  uint32_t end;              // この部分木の最後のノードの次の添字
  const ir::Node* source;    // パラメータ・条件・ポートは元の IR から読む
};
```

- ノード `index` の最初の子は `index + 1`、子 `child` の次の兄弟は `nodes[child].end`。部分木の範囲が `[index, end)` で表せる。実行時ノードは子を添字で持つ
- 平らにした木は構築が終わると捨てる。`Tree` に残るのは、実行時ノードの配列と、根から葉までの最長の段数（strand の容量に使う）だけ
- 実行状態は添字ごとのノード（`Node`）が持つ。Generator が各ノードに対して種類ごとのクラスを1つ作り、子の添字・パラメータ・条件の式・Action のインスタンスなどを渡す

| 置き場所 | 中身 |
| --- | --- |
| `SequenceNode` | 次に入る子の位置（`SequenceWithMemory` は失敗した子の位置を残す） |
| `FallbackNode` | 次に入る子の位置 |
| `ParallelNode` | 子ごとの結果（Idle・Running・Success・Failure） |
| `RepeatNode`・`RetryNode`・`WhileNode` | 子が完了した回数 |
| `TimeoutNode` | 期限 |
| `DelayNode` | 期限と、待っているか |
| `Action` | 開始済みか（`on_start` を呼んだか） |
| `Strand`（`Tree::main_`・`ParallelNode`） | 実行中のノードの stack（後述） |

### 構築 API

```cpp
TreeBuilder builder;
builder.register_node<MoveTo>("MoveTo");
builder.register_condition<IsBatteryLow>("IsBatteryLow");
auto tree = builder.build(text, "Main", blackboard, "trees.xml");  // 解析・最適化・葉の生成・ポートの接続
```

エラーはすべて `kodama::Error` で、tick 中には起きない。定義ファイルの誤り（構造、未知の種別やポート、ポートの不足、型の食い違い、リテラルの変換失敗、スクリプトの誤り、Condition と Action の書き場所の取り違え）は Analyzer がすべて位置付きで出す。

## Blackboard とポート

### スロット

```cpp
struct SlotBase {
  uint32_t version;        // 書き込むたびに +1
  const SlotType* type;    // 型ごとの操作（構築・文字列からの変換・代入）の表
  void bump();             // version++
};
template <class T> struct Slot : SlotBase { T value; };
```

- Blackboard はキー名 → スロットの表を持つが、**名前で引くのは構築時だけ**。実行時はスロットへのポインタを直接使う
- 同じキーを別の型で使うと構築時にエラー
- `build` は、まだないキーのスロットを1つの領域にまとめて確保する。すでにあるキーはそのスロットを使う
- `Blackboard::set(key, v)` は実行時にも使えるが、毎回ハッシュ検索が走る。頻繁に書くなら `slot<T>(key)` でポインタを取っておく

### ポート

| 型 | 中身 | 読み書き |
| --- | --- | --- |
| `In<T>` | `const Slot<T>*` | `*in`、`in->`、`in.get()`。ポインタを1回たどるだけ |
| `Out<T>` | `Slot<T>*` | `set(v)` で書いて `bump()`。`reference()` で直接いじったら `touch()` |

ポートは `Action`・`Condition`・`Decorator`・`Control` のメンバとして宣言する。`In` / `Out` のコンストラクタは `Component*` を受け取る。`register_node<T>` / `register_condition<T>` が `T` を1回作ってポートの一覧を読むので、Analyzer は葉を作る前にポートを検査できる。宣言は `Component` には残さず、作っている間だけ立てる受け皿に集める（[build_pipeline.md](build_pipeline.md)）。

```cpp
struct Approach : Action {
  In<double> speed{this, "speed", 0.5};
  Out<int> count{this, "count"};
};
```

属性値（Condition の呼び出しでは引数の値）の解釈：

| 属性値 | 呼び出しの引数 | 意味 |
| --- | --- | --- |
| `"{key}"` | `key` | Blackboard の `key` を参照する |
| それ以外 | リテラル | 構築時に `parse_value<T>` で変換し、名前のないスロットに入れる |
| 属性なし | 引数なし | 宣言のデフォルト値。デフォルトもなければ構築時にエラー |

- `parse_value<T>` は `std::string`・`bool`・数値型（`std::from_chars`）に対応。独自型は `kodama::Parse<T>::from(std::string_view)` を特殊化する
- 出力ポートは `{key}` 必須

## 実行モデル

### 考え方

tick のたびにルートからたどり直すと、深さに比例したコストがかかる。kodama は実行中のノードを **strand**（ルート側が先頭の stack）に積んでおき、次の tick はその先端から再開する。

- どのノードも `Node` で、`tick()`・`next(Status)`・`halt()` を持つ。`tick()` と `next()` は「この子を積む」「Running のまま留まる」「この Status で終わる」のどれかを返す（`NodeResult`）
- 積んだノードはすぐ `tick()` する。子を返されたら積んで `tick()`、終わったら pop して親の `next()` に結果を渡す。これを Running が出るまで繰り返す
- 経路の途中で毎 tick 確認が必要なノード（`enable_check()` したノード：`Timeout`・`While`）は、先端より先に `check()` で確認する。`tick()` は入るときだけ呼ばれる
- 1本の strand で `tick()` する Action は 1 tick に1つまで（`used_action_`：`Action`・`Parallel`・`ParallelAll`）
- 経路が枝分かれする `Parallel` は、子ごとに別の strand を持つ

```mermaid
flowchart TD
  tick["Strand::tick()"] --> check["check するノードを根に近い順に check()<br/>Timeout の期限 / While の条件"]
  check -- "終わった" --> cut["その上を halt して外し、<br/>そのノードの結果を下に渡す"]
  check -- "全部通過" --> top["先端を tick()"]
  top --> result{"結果"}
  run --> result
  result -- "子を積む" --> action{"Action で、<br/>この tick に Action を<br/>tick() 済み？"}
  action -- "いいえ" --> run["積んだノードを tick()"]
  action -- "はい" --> wait(["積むだけで、この tick は終わり"])
  result -- "Running" --> done(["この tick は終わり"])
  result -- "終わった" --> up["pop して、下のノードの next() に結果を渡す"]
  cut --> up
  up --> empty2{"strand は空？"}
  empty2 -- "はい" --> finish(["strand の結果"])
  empty2 -- "いいえ" --> result
```

### strand

```cpp
class Strand {
 public:
  explicit Strand(Tree& tree);
  void start(uint32_t root);  // 次の tick() の最初に root を積んで入る
  Status tick();              // 積まれている先端から 1 tick 進める
  void halt();                // 全部外す
  bool is_running() const;    // 積まれているか、start() されてまだ積んでいない
  std::vector<uint32_t> path() const;  // 積まれているノードの添字（Node::index_ から作る）

 private:
  Tree& tree_;                               // ノードと Context、状態の記録
  std::unique_ptr<Node*[]> path_;            // 実行中のノード。ルート側が先頭で、末尾が次に tick される
  uint32_t path_size_;
  std::unique_ptr<uint32_t[]> checkpoints_;  // path_ の中の check するノードの位置
  uint32_t checkpoint_count_;
  uint32_t pending_root_;                    // start() されてまだ積んでいない根
};
```

- 持ち主がそれぞれ持つ。メインの1本は `Tree`、Parallel の子ごとの1本は `ParallelNode`
- 容量はツリーの最大の深さで固定した配列なので、tick 中にヒープ確保も容量の確認も起きない
- 添字ではなく `Node*` を積み、先端や check するノードに `Tree` のノードの表を引かずに触る。`push` / `pop` は cpp の中で `inline` にする（付けないと GCC はインライン化せず、木をたどるコストが約 1.3 倍になる）
- 積むときに `need_check_` なら `checkpoints` に位置を記録し、pop で外す

### tick の流れ

1. `inbox_.drain()`：他スレッドから `post()` された変更を適用する。空なら atomic を1回読むだけ
2. `context_.new_tick()`：tick 番号を進め、時刻のキャッシュを無効にする
3. `main_.tick()`：メインの strand を 1 tick 進める

ツリーは1本で、終わったらそれで終わり。根は build の最後に `Tree::initialize()`（`main_.start(0)`）が予約し、最初の `Strand::tick()` の最初に積んで入る。`Strand::tick()` は、積まれているか根を予約した strand だけを受け取る。終わって空になったツリーをやり直すときは、呼び出し側が `Tree::initialize()` で根を予約し直す。Parallel は子をまだ始めていなければ（結果が Idle）`start()` してから `tick()` する。

根を `start()` ですぐ積まないのは、入る前の check するノードを検査しないため。根も子と同じく、積んですぐ `tick()` して入る。strand に載っているのに入っていないノードは、Action の枠を待つ Action（下の「1 tick に Action は1つ」）だけになる。check するノードの `tick()` と `next()` は子を積むか終わるかで、子を積まずに Running で留まらないので、入ったあとに先端になることはない（debug ビルドでは `Strand` が assert で確かめる）。

`run` の中身：

0. **根を予約していれば**、それを積んで `tick()` する（3 へ）。1・2 は行わない
1. **check するノードを根に近い順に `check()` する**。Running なら通過。終わったら、その上を先端から halt して外し、そのノードの結果を下に渡す（3 へ）。外が偽なら内は確かめない
   - **Timeout**：期限を過ぎていたら Failure。期限は子より先に確認するので、期限切れの tick に子は tick されない
   - **While**：条件が偽なら `else`（既定 Failure）。偽になった tick に子は tick されない
2. **先端を `tick()` する**：Action なら `Action::tick`、Parallel なら子の strand を回す、待機中の `Delay` なら期限を確かめて子に入る、`KeepRunningUntilFailure` なら子に入り直す
3. **結果に応じて積み下ろす**
   - 子を返されたら積んで `tick()` する
   - 終わったら pop して、すぐ下のノードの `next()` に結果を渡す。`next()` は次の子を返すか、自分も終わる
   - strand が空になったら、それがこの strand の結果
   - Running が出たら、この tick は終わり

Running が続く間のコストは「check するノードの数 + 先端の tick」で、ツリーの深さには関係しない。

### 1 tick に Action は1つ

1 tick を制御周期1回ぶんとして扱い、1本の strand で `tick()` する Action を1つまでにする。

- `run` は、この tick に `used_action_` のノードを `tick()` したかを覚えておく。2つめの Action に進んだら、積むだけでこの tick を終える。その Action は次の tick に先端として `start` → `tick` される
- `Script` と、Optimizer が作った定数（`ConstantAction`）は Action に数えない。どちらも Blackboard のほかに作用せず、すぐ終わる。どちらも `Action` を継承するが、`detail::InstantAction` を渡して作るので Action の枠を使わない
- `AlwaysSuccess`・`AlwaysFailure`・`Sleep` は組み込みの Action なので数える。最適化すると `AlwaysSuccess`・`AlwaysFailure` は定数になり、数えなくなる。そのため最適化で、終わるまでの tick 数が減ることがある（Action の呼ばれる順序と Blackboard への書き込みは変わらない）
- check するノードが終わって halt したときは、この tick に Action を `tick()` していないので、同じ tick に次の Action へ進める
- `Repeat`・`Retry`・`While` の子が Action なら、2回目以降は次の tick に回る。子が `Script` だけなら、1 tick の中で回りきる

### 制御ノード

| Kind | 動作 |
| --- | --- |
| `Sequence` | 子を順に実行。Running ならそこで止まる。Failure で終了し、次回は先頭から |
| `SequenceWithMemory` | Sequence と同じ。ただし Failure の後は、次に入ったとき失敗した子から再開する（halt されても、実行中でなければ記憶は残る） |
| `Fallback` | Sequence の Success と Failure を入れ替えたもの |
| `Parallel` | 全部の子をそれぞれの strand で tick する。完了した子は次から tick しない。成功数・失敗数がしきい値に達したら、残りを halt して終了。失敗数が「子の数 − 成功のしきい値」を超えたら、成功には届かないので Failure（BT.CPP と同じ） |
| `ParallelAll` | 全部の子を tick し、全部が終わってから、失敗数 ≥ `parameter` なら Failure、そうでなければ Success |
| `Inverter` / `ForceSuccess` / `ForceFailure` | 結果を反転・固定する。Running はそのまま |
| `KeepRunningUntilFailure` | 子が Success なら自分が先端に留まって Running を返し、次の tick に子へ入り直す。Failure で終了 |
| `Repeat` / `Retry` | 子が Success（Retry は Failure）のたびに入り直し、規定回数で終わる。`-1` で無限 |
| `Timeout` | 入ったときに期限を決める。Running 中は、子より先に期限を確認する。`milliseconds <= 0` なら子を実行せずに Failure |
| `Delay` | `parameter` ミリ秒のあいだ先端で Running を返してから、子に入る |
| `If` | 子に入るときだけ条件を評価し、偽なら子を実行せず `second_parameter` の Status（既定 Success）を返す |
| `While` | 子に入るときと、子が Running の間は毎 tick 子より先に条件を評価する。偽なら子を halt して `second_parameter` の Status（既定 Failure）を返す。子が Success なら、条件が真のうちは `parameter`（`loop_count`）回まで入り直し、回数に達すれば Success。`-1`（既定）で無限。子が Failure なら Failure |
| `Switch` | 子に入るときだけ case の条件を前から評価し、最初に真の case の子、なければ最後の子（default）を実行する |
| `IfElse` | 子に入るときだけ条件を評価し、真なら 1 番目、偽なら 2 番目の子を実行する |

`Parallel` のしきい値は、正の値ならその数、負の値なら「子の数 + 値 + 1」（`-1` で全部）、0 なら成功は全部・失敗は1。どちらも 1 から子の数までで、範囲の外は構築時エラー。失敗のしきい値は「子の数 − 成功のしきい値 + 1」を上限に切り詰める（成功に届かなくなった時点で Failure にする）。子の数は Analyzer のあとで変わらないので、Analyzer が確定した値を `ir::Control` の `parameter`・`second_parameter` に入れ、Generator はそのまま `ParallelNode` に渡す。

### Parallel

```
親の strand:     path = [0, 1]                       ← Parallel(1) は親の strand の先端
子の strand #0:  path = [2, 3]                       ← 子 2 の経路
子の strand #1:  path = [5, 6, 7], checkpoints = [1] ← 子 5 の経路（6 の Timeout が check するノード）
```

- Parallel は親の strand では先端（Action と同じ扱い）で、親の strand からは Parallel 全体で Action 1つに数える
- `tick()` されると、終わっていない子の strand をそれぞれ `tick()` する。まだ始めていない子は `start()` してから。各子の strand は自分の Action の枠を持つので、子ごとに 1 tick に Action を1つずつ進める
- 親の strand ですでに Action を `tick()` していたら、Parallel は積まれるだけで、子は次の tick から始まる
- **しきい値**：子を順に tick している途中で成功数か失敗数がしきい値に達したら、その場で決まり、残りの子はその tick では tick しない（BT.CPP と同じ）。終わるときは子の strand をすべて halt して空にする

### halt

`Strand::truncate(length)` が、strand の位置 `length` より上を先端から順に、各ノードの `halt()` を呼んで pop する。子 → 親の順に止まる。

- `Action` は開始済みのときだけ `on_halt()` を呼ぶ
- `ParallelNode` は子の strand をすべて halt する
- そのほかのノードは、入る前の状態に戻す（`Sequence` の位置など）
- `Tree::halt()` はメインの strand を `halt()`（全部 `truncate`）する

### 時刻

`Context::now()` は、その tick で最初に呼ばれたときだけ `steady_clock::now()` を呼び、以降はキャッシュを返す。時刻を使うノードがなければ、時刻取得は0回。`Tree::set_clock` で仮想時計に差し替えられる。

### 実行方式の比較（2026-12-02、旧実行系）

> 以下は旧実行系（Reactive 系・純粋な葉のメモ・Blackboard の変更を起点にした再評価を持ち、制御ノードを switch で実行する `Executor`）を作ったときの記録。そのとき採用したのは「混合」だったが、今の実行系は初めて入る部分も再帰せず strand に積む、表の「ストランド」に近い方式（上の「strand」「tick の流れ」）。

この方式に決める前に、4つの実行方式を実装して比べた（`bench/results/2026-12-02_engine_comparison.csv`）。

| 方式 | 中身 | 結果 |
| --- | --- | --- |
| 再帰 | 毎 tick ルートから再帰 | 一瞬で終わるツリーは最速。Running 中も深さに比例する（深さ200で約1.5μs） |
| SuperNode | Reactive・Timeout・Parallel がそれぞれスタックを持ち、その間だけ再帰 | Parallel は最速。チェックポイントが多いと遅い（100個で約1.2μs）。一瞬で終わるツリーは再帰の約3倍遅い |
| ストランド | 経路を1本のスタックで持ち、チェックポイントは目印にする。初めて入る部分もスタック操作 | Running 中はほぼ最速。一瞬で終わるツリーは再帰の約3倍遅い |
| 混合（旧実行系で採用） | 初めて入る部分は再帰、Running なら経路を記録してストランドで再開 | 一瞬で終わるツリーは再帰並み（+5〜10%）、Running 中はストランド並み（深さ200で約7ns） |

## スレッドモデル

- tick を回すのは1スレッドだけ。Blackboard もスロットも、tick スレッド以外から直接触ってはいけない
- 他スレッドからは `Tree::post<T>(key, value)` で「Blackboard への書き込み」を送る。次の tick の先頭で、tick スレッド上で `Blackboard::set` される
- T は推論させず明示する（`post("x", 3)` が `int` になり、`int64_t` のスロットと合わずに tick の中で例外になるのを防ぐ）。型が合わないときは、tick の中で例外になり、その tick で残りの post は捨てられる
- 別々の post は別の tick に分かれて反映されることがある。一緒に変わるべき値は1つの struct 型のスロットにまとめる
- Inbox はロックを使わない。送る側は CAS で連結リストに積み（lock-free）、tick スレッドは `exchange` でまとめて取る（wait-free）
- `Tree::wake()` で、`Tree::sleep(duration)` で待っているループを即座に起こす

```cpp
// ROS コールバック（別スレッド）
tree.post<bool>("target_visible", visible);
tree.wake();

// メインループ
while (rclcpp::ok()) {
  if (tree.tick() != Status::Running) tree.initialize();  // 終わったらやり直す
  tree.sleep(10ms);  // wake() で即座に起きる
}
```

## 性能

WSL2（Intel Core i7-13700H、GCC 15.2）で、BT.CPP 4.11.1 と同じバイナリ内で計測した 1 tick あたりの時間（`bench/results/latest.csv`）。kodama は最適化なし。CPU を P コアに固定し、10回実行した中央値。計測の条件、ケースの中身とグラフは [`bench/README.md`](../bench/README.md)。

| ケース | BT.CPP | kodama |
| --- | --- | --- |
| 葉1個 | 102 ns | 4.3 ns |
| 葉が Running のまま、深さ200 | 14.6 μs | 3.9 ns |
| 条件×256（BT.CPP は ReactiveSequence、kodama は `While`） | 37.5 μs | 394 ns |
| `Timeout` + 葉1個 | 2.3 μs | 24 ns |
| ポートの読み出し（Blackboard のキー） | 146 ns | 4.7 ns |
| 配達ロボットのツリー p50 / p99 / p99.9 | 1.1 / 3.4 / 6.5 μs | 25 / 61 / 88 ns |
| 条件30個の Reactive なツリー p50 / p99 / p99.9 | 5.4 / 8.3 / 19.3 μs | 44 / 56 / 119 ns |

- 配達ロボットのツリーは [`example/trees/delivery.xml`](../example/trees/delivery.xml) と同じ形（SubTree・`Timeout`・`Retry`・`Script`、条件1つの `While`）
- 条件30個の Reactive なツリーは、BT.CPP が Reactive の条件30個を含む66ノード、kodama が同じ動きを `While` と式の中の条件で書いた38ノード。BT.CPP の苦手な所に寄せたストレステスト
- kodama は 1 tick に Action を1つしか進めないので、Sequence の下に葉を並べたケース（`Wide<N>`）は同じ仕事量の比較にならず、表には入れていない

## 既知の制約・未実装

### 未実装

- `WhileDoElse`
- 独自の制御ノード（子が複数）の登録
- Pre/Post 条件の属性（`_skipIf` など）。`If`・`While` で代用する
- 制御ノードのパラメータ（`milliseconds` など）は整数リテラルのみ。Blackboard や SubTree の引数からは渡せない
- ROS 2 連携（`kodama_ros`）
- 可視化（状態変化の通知と UI）

### 実装上の制約

- Action の `tick()` や Condition の `evaluate()` が例外を投げると、そのまま `Tree::tick()` の外へ伝わる。どのノードで起きたかの情報は付かず、状態の整合性も保証しない
- `post()` は送るたびにヒープ確保が1回起こる。解放は tick スレッドで行う
- 1つの Blackboard を複数のツリーで共有できる
- `Tree` はコピーもムーブもできない（部品同士が参照し合っているため）。持ち回したいときは `std::unique_ptr<Tree>` にする
