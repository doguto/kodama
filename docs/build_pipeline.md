# 木の構築パイプライン

## 全体像

```mermaid
flowchart TD
  P[XmlParser] -- xml::Element --> A[KodamaAnalyzer]
  A -- ir::Tree --> O[KodamaOptimizer]
  O -- ir::Tree --> G[KodamaGenerator]
  G -- Tree --> done((実行))
```

| 段階 | 入力 → 出力 | 責務 |
| --- | --- | --- |
| XmlParser | テキスト → `xml::Element` | XML の構文解析のみ |
| KodamaAnalyzer | `xml::Element` → `ir::Tree`（入口のツリー） | 構文・構造の検査、SubTree の展開、組み込みノードの書き換え、スクリプトの構文解析、型推論と型検査 |
| KodamaOptimizer | `ir::Tree` → `ir::Tree` | 実行結果を変えない最適化（[optimization.md](optimization.md)） |
| KodamaGenerator | `ir::Tree` → `Tree` | 平坦化と実行時の配置、実行時ノードと Action・独自デコレータ・Condition の生成、スクリプトのコンパイル |

- エラーはすべて `kodama::Error` で、どの段階でも `file:line:column` を付ける
- 定義ファイルの誤りは Analyzer で出し切る。Optimizer は誤りを報告しない。Generator が報告するのは、登録された種別の生成で起きる誤りだけ

## 公開 API

入口は `TreeBuilder` だけで、各段階と `ir` は内部の実装とする（ヘッダは `src/` に置く）。

```cpp
kodama::TreeBuilder builder;
builder.register_node<MoveTo>("MoveTo");
builder.register_condition<IsBatteryLow>("IsBatteryLow");

auto tree = builder.build(text, "Patrol");                 // 新しい Blackboard
auto other = builder.build(text, "Recharge", blackboard);  // Blackboard を指定
```

- 入口のツリーの `id` は必須。どのツリーでも入口にできる（[design.md](design.md) の「ツリーと変数」）

- `register_node<T>(id, arguments...)` は Action と独自デコレータ・独自の制御ノードを、`register_condition<T>(id, arguments...)` は Condition を登録する。`T` が `Action`・`Decorator`・`Control`・`Condition` のどれを継承しているかで、XML のどこに書けるかが決まる。`arguments` はコピーして持ち、作るたびにコンストラクタへ渡す。生成関数そのものは受け取らない。登録の一覧（`NodeCatalog`）は `TreeBuilder` の内部に持ち、公開しない
- `build` は XmlParser → Analyzer → Optimizer → Generator を順に実行し、`std::unique_ptr<Tree>` を返す
- `set_optimization(false)` で Optimizer を止められる。最適化しても実行結果は変わらないが、ノードの数と添字は変わるので、定義ファイルどおりの構造を見たいときに使う
- `dump_ir(text, id, blackboard, file)` は `build` と同じ引数で XmlParser → Analyzer → Optimizer まで実行し、Generator に渡す直前の `ir::Tree` を人が読む文字列にして返す（`ir::dump`）。最適化の有無は `set_optimization` に従う。形式は固定しない
- `build` は定義の文字列を受け取り、ファイルは読まない。ゲームエンジンでは資源管理からバイト列で渡されることが多いため。エラーメッセージに出す名前は最後の引数で渡す
- 読み込みは起動時に1回だけで、典型的なツリーでも 1 ms に満たない（38ノードで約 0.2 ms）ので、定義を保持して使い回す仕組みは持たない。`Tree` を複数作るときや定義を読み直すときは、`build` をもう一度呼ぶ
- C++ で木を組み立てる API は持たない。テストと `kodama_check` は内部のヘッダを使う

## 中間表現

階層構造のまま持ち、最適化で書き換えやすくする。構成は [ir.md](ir.md)。

- 子の数は型で保証する。`Decorator` は子を 1 つ、`Control` は 1 つ以上持つ
- ノードの種類は固定で、処理（パス）が増えていくので、処理は `Visitor` で書く
- `Action` と独自デコレータ（`Kind::CustomDecorator`）・独自の制御ノード（`Kind::CustomControl`）と、式の中の Condition の呼び出し以外は組み込みで、意味がコンパイラに分かっている
- ノードは元ファイルの位置を持ち、Optimizer・Generator のエラーにも位置を出す
- 位置は `core` の `kodama::Location` で表し、xml・script・ir で共通に使う

## XmlParser

- インターフェースだけを `xml::parse` として固定し、実装は差し替えられるようにする
- スクリプトのエラー位置を列まで出すため、属性値の各文字の元の位置（`value_positions`）を返す。ライブラリ（pugixml・tinyxml2）は属性値の文字ごとの位置を返さないので、当面は自前の実装を使う

## KodamaAnalyzer

`<Kodama>` を解析し、入口のツリーを意味的に正しい `ir::Tree` にする。最適化はしない。入口以外のツリーも解析し、誤りを出す。入口を決めずに検査だけする `check` は検査ツールが使う。`PortSchema`（登録された種別ごとのポートの型）と、`build` に渡された `Blackboard` にすでにあるキーと型の一覧を受け取る。

- ファイルの検査：`<Kodama>` は属性を持たない。複数の定義ファイルを受け取り、`<Tree>` の id はファイルをまたいで重複できない。入口の id の存在確認
- ツリーの検査：`<Variable>` は `<Tree>` の先頭に並べ、その後にノードを 1 つ置く。宣言の重複と初期値
- 解析の順序：各ツリーは 1 回だけ解析し、シグネチャと SubTree を展開した木をキャッシュする。SubTree に当たったとき、呼び出し先がまだ解析されていなければその場で解析する。再帰呼び出しはエラーにする
- 要素の検査：使える属性、子の数、整数パラメータ。`Parallel`・`ParallelAll` のしきい値は 1 から子の数まで（子の数から確定した値を IR に入れる）。ツリーの中身で `@` を使うのはエラー
- SubTree の引数：呼び出し先のシグネチャと照らし合わせる。呼び出し先の中身は見ない
  - 呼び出し先にないキー名はエラー
  - `{y}` は呼び出し側の `y` に呼び出し先の型を付ける。呼び出し先のキーが `exact` なら C++ の型、そうでなければスクリプトの型を付ける。`{@y}` は呼び出し側のシグネチャの `root_keys` に載せる
  - リテラルは呼び出し先の型として読めるか、呼び出し先が書き込まないかを検査する
  - `_autoremap` は、引数にない `_` で始まらないキーを呼び出し側の同じ名前のキーにつなぐ
  - 呼び出し先の `root_keys` は呼び出し側の `root_keys` に引き継ぐ
- SubTree の展開：呼び出し先の展開済みの木を複製し、呼び出しごとの `Scope` でキーを付け替えて埋め込む。非公開キーの接頭辞 `id#n/` の番号は呼び出し側の `<Tree>` ごと・id ごとに 1 から振り、呼び出し先のさらに奥の非公開キーには接頭辞を重ねる。根に求めるキーは展開済みの木の中では `@key` のまま持ち、入口で根のキーにする。非公開キーになった呼び出し先の変数は、名前を付け替えて初期値ごと引き継ぐ。展開した木で型推論をやり直さず、キーの型は呼び出し先から写す
- 入口：入口のツリーのキーと `root_keys`、`build` に渡された `Blackboard` にすでにあるキーの型を照らし合わせる。スクリプトの型だけが決まったキーは、既存のスロットの型をそのまま使う
- リテラルの引数は、呼び出し先のキーの型で読む（`float` のキーに `"2"` を渡すと 2.0）
- 書き換え：`Switch` の case を条件のスクリプト（`variable == case_k`）に、`If`・`While`・`IfElse` の `if` を条件のスクリプトにする。`If` の `else` の既定は Success、`While` は Failure。子を持つ未知の要素は、子が 1 つなら独自デコレータ、2 つ以上なら独自の制御ノードにする（登録されていれば登録の種類に従う）
- 削除した要素：`ReactiveSequence`・`ReactiveFallback`・`Condition`・`Precondition` は、`If`・`While` での書き方を示すエラーにする。Condition の種別名を要素に書いたときも同じ
- スクリプト：構文解析し、埋め込むときに SubTree の引数に合わせて変数名を付け替える。リテラルが渡された変数は定数にし、代入はエラーにする
- ポートの検査：`Action` と独自デコレータのノードごと、Condition の呼び出しごとに、種類名から `PortSchema` を引いて属性（呼び出しでは `ポート: 値` の引数）と照らし合わせる。呼び出しで同じ引数を2回書くのはエラー
  - 宣言されていない属性、デフォルト値のない入力ポートの省略はエラー
  - 入力ポートのリテラルは、ポートの型として読めるかを検査する
  - 出力ポートは `{key}` 必須
  - `{key}` のポートは、そのキーの C++ の型を決める手がかりになる
- 型推論：ツリーごとにすべてのキーの型を確定させ、シグネチャと `Tree::environment` に入れる
  - 手がかりは、Action・独自デコレータのポート、Condition の呼び出しの引数がつながるポート、`<Variable>` の宣言、呼び出し先のシグネチャ、スクリプトの代入。`build` に渡された `Blackboard` は入口の照らし合わせにだけ使い、ツリーの型推論には使わない
  - キーの型は 2 段で持つ。C++ の型（`std::type_info`）はポート同士や既存のスロットとの一致の検査に使い、スクリプトの型（int・float・bool・string）はスクリプトが読み書きするキーにだけ付ける
  - スクリプトの代入からの推論は不動点まで繰り返す（int に float を代入すると float に広げる）
  - 型の不一致、スクリプトで扱えない C++ の型をスクリプトで使うこと、どの手がかりからも型が決まらないキーはエラー。エラーには関係するすべての位置を付ける

## KodamaOptimizer

入口の `ir::Tree` を、実行結果を変えずに速く動く形にする。Optimizer は誤りを報告しない。何を最適化するか、なぜ結果が変わらないかは [optimization.md](optimization.md)。`TreeBuilder::set_optimization(false)` のときは Optimizer を実行しない。

```cpp
Optimizer(catalog, blackboard).optimize(tree);
```

`Optimizer` は次の 2 つの Optimizer を順に呼ぶ。木の組み立て直しは Analyzer と同じく、`NodeOptimizer` → ノードの種類ごとの Optimizer（`node/`）と分ける。

### 1. 木の組み立て直し（`NodeOptimizer`）

ノードを種類ごとの Optimizer に振り分け、葉から根へ組み立て直す。各 Optimizer は子を組み立て直してから、自分を結果の同じ部分木に置き換える（入れ子の平坦化、不要なデコレータの除去、定数の畳み込みなど）。

### 2. スロット配置（`SlotLayoutOptimizer`）

型の確定したキーに、連続した領域の中の位置を割り当てる。Generator はこの配置に従って、スロットを一括で確保する。`Blackboard` にすでにあるキーは対象から外し、既存のスロットを使う。配置がない場合、Generator はスロットを 1 つずつ確保する。

## KodamaGenerator

`ir::Tree`・登録された種別・`Blackboard` から `Tree` を作る。IR は読むだけで書き換えない。

1. IR を行きがけ順の配列（`FlatTree`）に平坦化し、根から葉までの最長チェーンを数える
2. スロット配置に従って、まだないスロットを確保し、`<Variable>` の初期値を入れる。型は Analyzer で検査済み
3. 各ノードに種類ごとのノードを作る。組み込みのノードは `src/builtin/` のもの。登録された Action・独自デコレータ・独自の制御ノードはそれ自体が `Node` なので、生成して各ポートにスロットへのポインタを入れ、そのまま使う。リテラルとデフォルト値は名前のないスロットに入れる
4. 条件を `script::compile_condition`、スクリプトを `script::compile_script` で型の決まった式の木にする。Condition の呼び出しは、そのたびに Condition を生成してポートをつなぎ、式の木の葉にする
5. 実行時ノードを `Tree` に渡し、`Tree::initialize()` で根を積む

平坦化した配列は Generator の中だけで使い、構築が終わると捨てる。`Tree` に残るのは実行時ノードの配列と最長チェーンだけ。エラーの位置は IR のノードから取る。

## ポート

ポートは `Action`・`Condition`・`Decorator`・`Control`（どれも `Component` を継承する）のメンバとして宣言する。名前・型・デフォルト値を書くのはこの 1 か所だけ。

```cpp
struct IsBatteryLow : Condition {
  In<double> battery{this, "battery"};
  In<double> threshold{this, "threshold", 0.2};

  bool evaluate() override { return *battery < *threshold; }
};
```

- `In` / `Out` は作られるときに、名前・型・デフォルト値・自分の場所を宣言する。宣言は持ち主にも `In<T>` / `Out<T>` にも残さず、builder が `T` を作っている間だけ立てる受け皿（`PortDeclarationScope`）に集める。宣言を読むのは作った直後だけなので、tick で触るオブジェクトを小さく保てる。`In<T>` / `Out<T>` 自体はスロットへのポインタ 1 つ
- 受け皿が集めるのは、立てたあとに最初に作られた `Component`（基底はメンバより先に作られるので、作ろうとしている `T` 自身）の宣言だけ。コンストラクタの中で別の `Component` を作っても、そのポートは混ざらない。builder の外で作ったときは宣言を捨てる
- `TreeBuilder::register_node<T>` / `register_condition<T>` は `T` を 1 回だけ作り、集めたポートの一覧を `NodeSchema` として保存する。作ったものは捨てる
- Generator は Action・独自デコレータ・独自の制御ノード・Condition を `Tree` がノードをまとめて置く領域（[design.md](design.md) の「定義とインスタンス」）に作り、集めた宣言をたどってスロットへのポインタを入れる
- コンストラクタに副作用を持たせない（登録時に一度作って捨てるため）。受け取った参照を持つだけにし、外部との接続などの準備は `start()` か準備用のフックで行う
- ポートの有無は条件で変えられない。省略できるポートはデフォルト値で表す
- 外部のオブジェクトを渡すときは `register_node` / `register_condition` の引数でコンストラクタに渡す（参照は `std::ref`）。Blackboard には置かない。Blackboard は tick スレッド専用で、センサスレッドなどと共有するオブジェクトを置けないため
