# 中間表現（IR）

Analyzer が XML の入口のツリーから作り、Optimizer が書き換え、Generator が実行用の `Tree` にする。定義は `src/builder/ir.hpp` と `src/script/ast.hpp`。

```mermaid
classDiagram
  direction LR
  Tree *-- Node : root
  Tree *-- "*" Variable
  Node <|-- Action
  Node <|-- Script
  Node <|-- Constant
  Node <|-- Decorator
  Node <|-- Control
  Decorator *-- Node : child
  Control *-- "1..*" Node : children
  Script *-- "1..*" Statement : statements
  Decorator *-- "0..1" Expression : condition
  Control *-- "*" Expression : cases
  Statement *-- Expression : value
```

## ir::Tree

`build(text, id)` で指定した入口の `<Tree id="...">`。`<Kodama>` 直下のほかの `<Tree>` は、Analyzer が検査と SubTree の展開に使うだけで、IR にはならない。

| メンバ | 内容 |
| --- | --- |
| `root` | `<Tree>` の子のノード 1 つ。SubTree は展開済み |
| `variables` | `<Variable name type initial_value>`。展開した呼び出し先の変数のうち非公開キーになったものも、付け替えた名前で含む |
| `keys` | 展開後のすべてのキーの C++ の型（`SlotType`）。Generator がスロットを確保する |
| `environment` | スクリプトから見たキーの型。Generator がスクリプトのコンパイルに使う |
| `slot_layout` | まとめて確保するキーの並び。SlotLayoutOptimizer が設定する |

入口のツリーは根なので、根に求めるキー `{@key}` は `key` そのものになる。

### SubTree の展開

`<SubTree>` に当たるノードはない。Analyzer が呼び出し先の `root` を複製し、名前を付け替えて埋め込む（`SubTreeAnalyzer`・`NodeRemapper`）。

```xml
<Tree id="Main">
  <SubTree id="Move" target="{goal}" speed="3"/>
</Tree>
<Tree id="Move">
  <Sequence>
    <Script code="tmp := speed * 2"/>
    <MoveTo target="{target}"/>
  </Sequence>
</Tree>
```

```mermaid
flowchart LR
  subgraph after["Main の root（展開後）"]
    s["Control Sequence<br/>name: Move/Sequence"]
    a["Script<br/>Move#1/tmp := 3 * 2"]
    b["Action MoveTo<br/>target = {goal}"]
    s --> a
    s --> b
  end
```

| 呼び出し先のキー | 付け替え先 |
| --- | --- |
| 引数でキーを渡した（`target="{goal}"`） | 呼び出し側のキー `goal` |
| 引数でリテラルを渡した（`speed="3"`） | リテラル。スクリプトの変数は `Literal` の式に、ポートは `Form::Literal` になる |
| `_autoremap="true"` で渡していない（`_` で始まるものを除く） | 同じ名前のキー |
| それ以外 | 非公開キー `{id}#{id ごとの呼び出し回数}/{key}`（`Move#1/tmp`） |

- ノードの名前には `{id}/` を付ける
- `{@key}` は付け替えず、根まで持ち上げる

## ir::Node

すべてのノードは `name`（要素名。SubTree の中のノードは `{id}/` を付ける）と元ファイルの `location` を持つ。

| クラス | 子 | XML の要素 | 主なメンバ |
| --- | --- | --- | --- |
| `Action` | なし | 登録された Action（組み込みの `AlwaysSuccess`・`AlwaysFailure`・`Sleep` を含む） | `type`（要素名）・`ports` |
| `Script` | なし | `<Script code>` | `code` |
| `Constant` | なし | なし。Optimizer だけが作る（`AlwaysSuccess`・`AlwaysFailure`、条件がリテラルの偽になった `If`・`While`、`Timeout(<=0)` など）。定数はこの形だけで表す | `status` |
| `Decorator` | 1 つ | 組み込みのデコレータ・`<If>`・`<While>`・登録された Decorator | `kind`・`parameter`・`second_parameter`・`condition`・`type`・`ports`・`child` |
| `Control` | 1 つ以上 | `Sequence` 系・`Fallback`・`Parallel` 系・`Switch`・`IfElse`・登録された Control | `kind`・`parameter`・`second_parameter`・`cases`・`type`・`ports`・`children` |

Condition（`register_condition` で登録した種別）は IR のノードにならない。式の中の呼び出し（`Expression` の `Call`）として `code`・`condition`・`cases` の中にある。

`Decorator` と `Control` の `kind`（`kodama::builder::Kind`）と属性：

| 要素 | `kind` | `parameter` | `second_parameter` | その他 |
| --- | --- | --- | --- | --- |
| `Sequence`・`SequenceWithMemory`・`Fallback` | 同名 | | | |
| `Parallel` | `Parallel` | 成功のしきい値（`success_count` から確定） | 失敗のしきい値（`failure_count` から確定し、成功に届かなくなる数で切り詰める） | |
| `ParallelAll` | `ParallelAll` | 成功のしきい値（子の数） | 失敗のしきい値（`max_failures`、既定 1） | |
| `Switch`・`SwitchN` | `Switch` | case の数 | | `cases`：各 case の条件。`children`：case ごと + default |
| `Inverter`・`ForceSuccess`・`ForceFailure`・`KeepRunningUntilFailure` | 同名 | | | |
| `Repeat` | `Repeat` | `cycles` | | |
| `Retry`・`RetryUntilSuccessful` | `Retry` | `attempts` | | |
| `Timeout`・`Delay` | 同名 | `milliseconds` | | |
| `If` | `If` | | `else`（条件が偽のときの `Status`。既定 Success） | `condition`：`if` の条件 |
| `While` | `While` | `loop_count`（既定 -1 で無限） | `else`（条件が偽のときの `Status`。既定 Failure） | `condition`：`if` の条件 |
| `IfElse` | `IfElse` | | | `cases`：`if` の条件 1 つ。`children`：真のとき + 偽のとき |
| 登録された Decorator（未登録なら子が 1 つの要素） | `CustomDecorator` | | | `type`（要素名）・`ports` |
| 登録された Control（未登録なら子が 2 つ以上の要素） | `CustomControl` | | | `type`（要素名）・`ports` |

- ポートは `Argument` の並び。`{key}` は `Form::Key`、それ以外は `Form::Literal`。Analyzer が分解するので、後の段階では文字列を調べない
- ノードのクラスはどれも `final`。種類ごとの処理は `Visitor`（Generator の平坦化）か `ir::as<T>(node)`（Optimizer）で書く

## スクリプト（script::Statement・script::Expression）

属性値に書いたスクリプトを構文解析した結果。条件は式 1 つ、`<Script>` は代入文の列として持つ。

| 持つノード | 元の属性 | メンバ | 中身 |
| --- | --- | --- | --- |
| `Script` | `code` | `statements` | 代入文の列（`a := 1; b += a`） |
| `Decorator`（If・While） | `if` | `condition` | 条件式。ほかの種類では `nullptr` |
| `Control`（IfElse） | `if` | `cases[0]` | 条件式 |
| `Control`（Switch） | `variable`・`case_N` | `cases[N - 1]` | `variable == case_N`。Analyzer が組み立てる |

- `Statement` は `variable`（書き込むキー）・`operation`（`:=`・`+=` など）・`value`（式）
- `Expression` は `operation`（`Literal`・`Variable`・演算子・`Call`）と `children` の木。`Variable` の `text` は Blackboard のキー
- `Call` は登録された Condition の呼び出しで、`text` が種別名、`arguments` が引数の並び（`CallArgument`：`port`・キーか `is_key`・キー名かリテラルの `text`）。型は bool
- Generator は条件式と代入文の列を 1 つずつコンパイルする（条件は `script::compile_condition`、スクリプトは `script::compile_script`）。`Call` は、そのたびに Condition を生成してポートをスロットにつなぎ、式の木の葉にする

## Generator での対応

IR を行きがけ順にたどり、`FlatTree`（`FlatNode{kind, end, source}` の配列と最長チェーン。`src/builder/generator/flat_tree.hpp`）にする。そのあと各ノードに、種類ごとのノード（`Node` の派生。組み込みは `src/builtin/`）を1つ作る。`FlatTree` は構築が終わると捨て、`Tree` には実行時ノードの配列と最長チェーンだけが残る。

| IR | `FlatNode::kind` | ノード |
| --- | --- | --- |
| `Action` | `Action` | 登録された種別のインスタンス（`Action : Node`）そのもの。ポートはスロットにつなぐ |
| `Script` | `Script` | `ScriptAction`（`script::compile_script` の代入の列） |
| `Constant` | `Constant` | `ConstantAction`（いつも同じ Status） |
| `Decorator` | `kind` | `If`・`While` は条件の式の木を持つ `IfNode`・`WhileNode`、独自デコレータは登録された種別のインスタンス（`Decorator : Node`）そのもの。ほかは種類ごとのノード。どれも `Decorator` を継承し、子は作ったあとで設定する |
| `Control` | `kind` | `Switch`・`IfElse` は `cases` の式の木を持つ `SwitchNode`・`IfElseNode`、独自の制御ノードは登録された種別のインスタンス（`Control : Node`）そのもの。ほかは `SequenceNode`・`FallbackNode`・`ParallelNode`。どれも `Control` を継承し、子の一覧は作ったあとで設定する |

- `parameter`・`second_parameter` は `FlatNode::source` の IR から読み、実行時ノードを作るときに渡す。Parallel のしきい値は Analyzer が確定した値
- `end` は部分木の終わり（最後の子孫の次の位置）

## ir::Signature

Analyzer の中だけで使う、ツリーを単体で解析した結果。SubTree の呼び出し側は呼び出し先の中身を見ず、これだけで引数を検査する。`ir::Tree` には含まない。

| メンバ | 内容 |
| --- | --- |
| `keys` | ツリーのキーごとの型（`type`・C++ の型まで決まっているか `exact`）と、ツリーが書き込むか（`written`。書き込むキーにはリテラルを渡せない） |
| `root_keys` | `{@key}` で根に求めるキー |
