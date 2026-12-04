# 木の構築パイプライン

## 全体像

```mermaid
flowchart TD
  P[XmlParser] -- xml::Element --> A[KodamaAnalyzer]
  A -- ir::Module --> O[KodamaOptimizer]
  O -- ir::Module --> G[KodamaGenerator]
  G -- Tree --> done((実行))
```

| 段階 | 入力 → 出力 | 責務 |
| --- | --- | --- |
| XmlParser | テキスト → `xml::Element` | XML の構文解析のみ |
| KodamaAnalyzer | `xml::Element` → `ir::Module` | 構文・構造の検査、SubTree の展開、組み込みノードの書き換え、スクリプトの構文解析、型推論と型検査 |
| KodamaOptimizer | `ir::Module` → `ir::Module` | 最適化パスの適用（[optimazation.md](optimazation.md)） |
| KodamaGenerator | `ir::Module` → `Tree` | 平坦化と strand 配置、葉の生成、スクリプトのコンパイル |

- エラーはすべて `kodama::Error` で、どの段階でも `file:line:column` を付ける
- 定義ファイルの誤りは Analyzer で出し切る。Optimizer は誤りを報告しない。Generator が報告するのは、登録された葉の生成で起きる誤りだけ

## 公開 API

入口は `TreeBuilder` だけで、各段階と `ir` は内部の実装とする（ヘッダは `src/` に置く）。

```cpp
kodama::TreeBuilder builder;
builder.register_node<MoveTo>("MoveTo");

auto tree = builder.build("trees.xml", "Patrol");                 // 新しい Blackboard
auto other = builder.build("trees.xml", "Recharge", blackboard);  // Blackboard を指定
```

- 入口のツリーの `id` は必須。どのツリーでも入口にできる（[design.md](design.md) の「ツリーと変数」）

- `register_node<T>(id, arguments...)` は葉と独自デコレータを登録する。`arguments` はコピーして持ち、葉を作るたびにコンストラクタへ渡す。生成関数そのものは受け取らない。登録の一覧（`NodeCatalog`）は `TreeBuilder` の内部に持ち、公開しない
- `build` は XmlParser → Analyzer → Optimizer → Generator を順に実行し、`std::unique_ptr<Tree>` を返す
- `set_optimization(false)` で Optimizer を止められる。最適化しても実行結果は変わらないが、ノードの数と名前（`Tree::names()`・Tracer に見える構造）は変わるので、定義ファイルどおりの構造を見たいときに使う
- 文字列から作る `build_from_text` も持つ
- 読み込みは起動時に十数 µs なので、定義を保持して使い回す仕組みは持たない。`Tree` を複数作るときや定義を読み直すときは、`build` をもう一度呼ぶ
- C++ で木を組み立てる API は持たない。テストと `kodama_check` は内部のヘッダを使う

## 中間表現

最適化で書き換えやすいように、階層構造のまま持つ。ノードは子の数でクラスを分け、具体的な種類は `Kind` で表す。

```
Node（抽象）
├ Action      子なし。登録された葉
├ Script      子なし。<Script> / <Condition>
├ Decorator   子 1 つ。Inverter・Timeout・Retry・Precondition・独自デコレータ
└ Control     子 1 つ以上。Sequence・Fallback・Parallel・Switch
```

```cpp
namespace kodama::ir {

struct Argument {
  enum class Form { Key, Literal } form;
  std::string text;
};

using Ports = std::vector<std::pair<std::string, Argument>>;

class Visitor;

class Node {
 public:
  virtual ~Node() = default;
  virtual void accept(Visitor& visitor) = 0;

  std::string name;
  Location location;
};

class Action final : public Node {
 public:
  std::string type;
  Ports ports;
};

class Script final : public Node {
 public:
  std::shared_ptr<script::Code> code;
};

class Decorator final : public Node {
 public:
  Kind kind;
  int32_t parameter = 0;
  int32_t second_parameter = 0;            // Precondition は条件が偽のときの Status
  std::shared_ptr<script::Code> condition;  // Precondition
  std::string type;                         // 独自デコレータ（Kind::CustomDecorator）
  Ports ports;                              // 独自デコレータ
  std::unique_ptr<Node> child;
};

class Control final : public Node {
 public:
  Kind kind;
  int32_t parameter = 0;
  int32_t second_parameter = 0;
  std::vector<std::shared_ptr<script::Code>> cases;  // Switch。children は case ごと + default
  std::vector<std::unique_ptr<Node>> children;
};

class Visitor {
 public:
  virtual ~Visitor() = default;
  virtual void visit(Action& node) = 0;
  virtual void visit(Script& node) = 0;
  virtual void visit(Decorator& node) = 0;
  virtual void visit(Control& node) = 0;
};

struct Variable {
  std::string name;
  script::Type type;
  std::optional<std::string> initial_value;
  Location location;
};

// ツリーを単体で解析した結果。呼び出し側はこれだけを見る
struct Signature {
  struct Key {
    const SlotType* type;  // 検査ツールで、未登録の種別のポートにだけつながるキーは nullptr
    bool exact;            // ポートで C++ の型まで決まっている。false ならスクリプトの型だけが決まっている
    bool written;          // ツリーが書き込む（リテラルを渡せない）
    Location location;
  };
  std::map<std::string, Key, std::less<>> keys;
  std::map<std::string, Key, std::less<>> root_keys;  // {@key} で根に求めるキー
};

struct Tree {
  std::unique_ptr<Node> root;                    // SubTree は展開済み
  std::vector<Variable> variables;               // 非公開キーになった呼び出し先の変数を、付け替えた名前で含む
  Signature signature;
  KeyTypeTable keys;                             // 展開後のすべてのキーの C++ の型
  script::Environment environment;
  std::vector<std::pair<std::string, const SlotType*>> slot_layout;  // スロット配置のパスが設定する
};

struct Module {
  std::string file;
  std::string entry;  // 空なら入口を決めずに検査だけした（検査ツール）
  std::map<std::string, Tree, std::less<>> trees;
};

}  // namespace kodama::ir
```

- 子の数は型で保証する。`Decorator` は子を 1 つ、`Control` は 1 つ以上持つ
- ノードの種類は固定で、処理（パス）が増えていくので、処理は `Visitor` で書く
- `Action` と独自デコレータ（`Kind::CustomDecorator`）以外は組み込みで、意味がコンパイラに分かっている
- `Kind::Decorator` は `ir::Decorator` と紛らわしいので、`Kind::CustomDecorator` に改名する
- 属性値の `{key}` は Analyzer で `Argument` に分解し、後の段階では文字列を判定しない
- ノードは元ファイルの位置を持ち、Optimizer・Generator のエラーにも位置を出す
- 位置は `core` の `kodama::Location { int line, column; }` で表し、xml・script・ir で共通に使う

## XmlParser

- インターフェースだけを `xml::parse` として固定し、実装は差し替えられるようにする
- スクリプトのエラー位置を列まで出すため、属性値の各文字の元の位置（`value_positions`）を返す。ライブラリ（pugixml・tinyxml2）は属性値の文字ごとの位置を返さないので、当面は自前の実装を使う

## KodamaAnalyzer

`<Kodama>` を解析し、意味的に正しい `ir::Module` を作る。最適化はしない。`PortSchema`（登録された種別ごとのポートの型）と、`build` に渡された `Blackboard` にすでにあるキーと型の一覧を受け取る。

- ファイルの検査：`<Kodama>` は属性を持たない。複数の定義ファイルを受け取り、`<Tree>` の id はファイルをまたいで重複できない。入口の id の存在確認
- ツリーの検査：`<Variable>` は `<Tree>` の先頭に並べ、その後にノードを 1 つ置く。宣言の重複と初期値
- 解析の順序：各ツリーは 1 回だけ解析し、シグネチャと SubTree を展開した木をキャッシュする。SubTree に当たったとき、呼び出し先がまだ解析されていなければその場で解析する。再帰呼び出しはエラーにする
- 要素の検査：使える属性、子の数、整数パラメータ。ツリーの中身で `@` を使うのはエラー
- SubTree の引数：呼び出し先のシグネチャと照らし合わせる。呼び出し先の中身は見ない
  - 呼び出し先にないキー名はエラー
  - `{y}` は呼び出し側の `y` に呼び出し先の型を付ける。呼び出し先のキーが `exact` なら C++ の型、そうでなければスクリプトの型を付ける。`{@y}` は呼び出し側のシグネチャの `root_keys` に載せる
  - リテラルは呼び出し先の型として読めるか、呼び出し先が書き込まないかを検査する
  - `_autoremap` は、引数にない `_` で始まらないキーを呼び出し側の同じ名前のキーにつなぐ
  - 呼び出し先の `root_keys` は呼び出し側の `root_keys` に引き継ぐ
- SubTree の展開：呼び出し先の展開済みの木を複製し、呼び出しごとの `Scope` でキーを付け替えて埋め込む。非公開キーの接頭辞 `呼び出し名#n/` の番号は呼び出し側の `<Tree>` ごとに 1 から振り、呼び出し先のさらに奥の非公開キーには接頭辞を重ねる。根に求めるキーは展開済みの木の中では `@key` のまま持ち、入口で根のキーにする。非公開キーになった呼び出し先の変数は、名前を付け替えて初期値ごと引き継ぐ。展開した木で型推論をやり直さず、キーの型は呼び出し先から写す
- 入口：入口のツリーのキーと `root_keys`、`build` に渡された `Blackboard` にすでにあるキーの型を照らし合わせる。スクリプトの型だけが決まったキーは、既存のスロットの型をそのまま使う
- リテラルの引数は、呼び出し先のキーの型で読む（`float` のキーに `"2"` を渡すと 2.0）
- 書き換え：`Switch` の case を条件のスクリプト（`variable == case_k`）に、`Precondition` の `if` を条件のスクリプトにする。子を持つ未知の要素は独自デコレータにする
- スクリプト：構文解析し、埋め込むときに SubTree の引数に合わせて変数名を付け替える。リテラルが渡された変数は定数にし、代入はエラーにする
- ポートの検査：`Action` と独自デコレータのノードごとに、種類名から `PortSchema` を引いて属性と照らし合わせる
  - 宣言されていない属性、デフォルト値のない入力ポートの省略はエラー
  - 入力ポートのリテラルは、ポートの型として読めるかを検査する
  - 出力ポートは `{key}` 必須
  - `{key}` のポートは、そのキーの C++ の型を決める手がかりになる
- 型推論：ツリーごとにすべてのキーの型を確定させ、シグネチャと `Tree::environment` に入れる
  - 手がかりは、葉のポート、`<Variable>` の宣言、呼び出し先のシグネチャ、スクリプトの代入。`build` に渡された `Blackboard` は入口の照らし合わせにだけ使い、ツリーの型推論には使わない
  - キーの型は 2 段で持つ。C++ の型（`std::type_info`）はポート同士や既存のスロットとの一致の検査に使い、スクリプトの型（int・float・bool・string）はスクリプトが読み書きするキーにだけ付ける
  - スクリプトの代入からの推論は不動点まで繰り返す（int に float を代入すると float に広げる）
  - 型の不一致、スクリプトで扱えない C++ の型をスクリプトで使うこと、どの手がかりからも型が決まらないキーはエラー。エラーには関係するすべての位置を付ける

## KodamaOptimizer

`ir::Module` を書き換えるパスを順に適用する。どのパスも外してよく、外しても実行結果は変わらない。Optimizer は誤りを報告しない。何を最適化するか、なぜ結果が変わらないかは [optimazation.md](optimazation.md)。

```cpp
class Pass {
 public:
  virtual ~Pass() = default;
  virtual void run(ir::Module& module) = 0;
};
```

Optimizer は `std::vector<std::unique_ptr<Pass>>` を順に実行する。各パスは `ir::Module` をその場で書き換える。パスが必要とする情報はコンストラクタで受け取る。`TreeBuilder::set_optimization(false)` のときは Optimizer を実行しない。

### 1. 木の書き換え（`TreeRewriter`）

入口のツリーに、書き換え規則（`Rule`）を葉から根へ、各ノードで当てはまらなくなるまで適用する。規則は1つのノードとその子だけを見て、結果を変えずに木を小さくする（入れ子の平坦化、不要なデコレータの除去、定数の畳み込み、条件の結合など）。規則の一覧は `rules::standard_rules()`。

### 2. スロット配置（`SlotLayout`）

型の確定したキーに、連続した領域の中の位置を割り当てる。Generator はこの配置に従って、スロットを一括で確保する。`Blackboard` にすでにあるキーは対象から外し、既存のスロットを使う。このパスを外した場合、Generator はスロットを 1 つずつ確保する。

## KodamaGenerator

`ir::Tree`・登録された種別・`Blackboard` から `Tree` を作る。IR は読むだけで書き換えない。

1. IR を行きがけ順の配列に平坦化し、最大の深さ・Parallel のしきい値・strand の割り当てを計算する
2. スロット配置に従って、まだないスロットを確保し、`<Variable>` の初期値を入れる。型は Analyzer で検査済み
3. 登録された葉を生成し、各ポートにスロットへのポインタを入れる。リテラルとデフォルト値は名前のないスロットに入れる
4. スクリプトを `Program` にコンパイルする
5. `Invalidation` と `Executor` を作る

平坦化した配列は実行用のデータとして `Tree` が持ち、外には公開しない。エラーの位置は IR のノードから取る。

## ポート

ポートは葉のメンバとして宣言する。名前・型・デフォルト値を書くのはこの 1 か所だけ。

```cpp
struct IsBatteryLow : Leaf {
  In<double> battery{this, "battery"};
  In<double> threshold{this, "threshold", 0.2};

  Status tick(Context&) override { return *battery < *threshold ? Status::Success : Status::Failure; }
};
```

- `In` / `Out` は作られるときに、持ち主の葉へ名前・型・デフォルト値・自分の場所を登録する。名前とデフォルト値は葉の側の一覧に置き、`In<T>` / `Out<T>` 自体はスロットへのポインタ 1 つのままにする
- `TreeBuilder::register_node<T>` は `T` を 1 回だけ作り、登録されたポートの一覧を `NodeSchema` として保存する。作った葉は捨てる
- Generator は葉を作ったあと、ポートの一覧をたどってスロットへのポインタを入れる
- コンストラクタに副作用を持たせない（`register_node` で一度作って捨てるため）。受け取った参照を持つだけにし、外部との接続などの準備は `start()` か準備用のフックで行う
- ポートの有無は条件で変えられない。省略できるポートはデフォルト値で表す
- 純粋な葉は、コンストラクタでメンバの `pure = true` にする
- 葉に外部のオブジェクトを渡すときは `register_node` の引数でコンストラクタに渡す（参照は `std::ref`）。Blackboard には置かない。Blackboard は tick スレッド専用で、センサスレッドなどと共有するオブジェクトを置けないため
