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
  Script *-- Code : code
  Decorator *-- "0..1" Code : condition
  Control *-- "*" Code : cases
  Code *-- "*" Statement
  Code *-- Expression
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

`<SubTree>` に当たるノードはない。Analyzer が呼び出し先の `root` を複製し、名前を付け替えて埋め込む（`SubTreeAnalyzer`・`NodeCopier`）。

```xml
<Tree id="Main">
  <SubTree id="Move" name="m" target="{goal}" speed="3"/>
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
    s["Control Sequence<br/>name: m/Sequence"]
    a["Script<br/>m#1/tmp := 3 * 2"]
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
| それ以外 | 非公開キー `{name}#{name ごとの呼び出し回数}/{key}`（`m#1/tmp`） |

- ノードの名前には `{name}/` を付ける。`name` が無ければ SubTree の `id`
- `{@key}` は付け替えず、根まで持ち上げる

## ir::Node

すべてのノードは `name`（`name` 属性、無ければ要素名）と元ファイルの `location` を持つ。

| クラス | 子 | XML の要素 | 主なメンバ |
| --- | --- | --- | --- |
| `Action` | なし | 登録された葉（組み込みの `AlwaysSuccess`・`AlwaysFailure`・`Sleep` を含む） | `type`（要素名）・`ports` |
| `Script` | なし | `<Script code>`・`<Condition if>` | `code` |
| `Constant` | なし | なし。Optimizer だけが作る（`AlwaysSuccess`・`AlwaysFailure`、条件がリテラルになった `<Condition>`、`Timeout(<=0)` など）。定数はこの形だけで表す | `status` |
| `Decorator` | 1 つ | 組み込みのデコレータ・`<Precondition>`・`<If>`・子を持つ登録されたノード | `kind`・`parameter`・`second_parameter`・`condition`・`type`・`ports`・`child` |
| `Control` | 1 つ以上 | `Sequence` 系・`Fallback` 系・`Parallel` 系・`Switch`・`IfElse` | `kind`・`parameter`・`second_parameter`・`cases`・`children` |

`Decorator` と `Control` の `kind`（`kodama::Kind`）と属性：

| 要素 | `kind` | `parameter` | `second_parameter` | その他 |
| --- | --- | --- | --- | --- |
| `Sequence`・`SequenceWithMemory`・`ReactiveSequence`・`Fallback`・`ReactiveFallback` | 同名 | | | |
| `Parallel` | `Parallel` | `success_count` | `failure_count` | |
| `ParallelAll` | `ParallelAll` | `max_failures`（既定 1） | | |
| `Switch`・`SwitchN` | `Switch` | case の数 | | `cases`：各 case の条件。`children`：case ごと + default |
| `Inverter`・`ForceSuccess`・`ForceFailure`・`KeepRunningUntilFailure` | 同名 | | | |
| `Repeat` | `Repeat` | `cycles` | | |
| `Retry`・`RetryUntilSuccessful` | `Retry` | `attempts` | | |
| `Timeout`・`Delay` | 同名 | `milliseconds` | | |
| `Precondition` | `Precondition` | | `else`（条件が偽のときの `Status`。既定 Failure） | `condition`：`if` の条件 |
| `If` | `Precondition` | | Success（偽なら子を飛ばす） | `condition`：`if` の条件 |
| `IfElse` | `IfElse` | | | `cases`：`if` の条件 1 つ。`children`：真のとき + 偽のとき |
| 子を 1 つ持つ登録されたノード | `CustomDecorator` | | | `type`（要素名）・`ports` |

- ポートは `Argument` の並び。`{key}` は `Form::Key`、それ以外は `Form::Literal`。Analyzer が分解するので、後の段階では文字列を調べない
- ノードのクラスはどれも `final`。種類ごとの処理は `Visitor`（Generator の平坦化）か `ir::as<T>(node)`（Optimizer）で書く

## script::Code

属性値に書いたスクリプトを構文解析した結果。属性値 1 つに `Code` が 1 つ。

| 持つノード | 元の属性 | `is_condition` | 中身 |
| --- | --- | --- | --- |
| `Script`（`<Condition>`） | `if` | true | `condition`：条件式 |
| `Script`（`<Script>`） | `code` | false | `statements`：代入文の列（`a := 1; b += a`） |
| `Decorator`（Precondition・If） | `if` | true | `condition`：条件式 |
| `Control`（IfElse） | `if` | true | `cases[0]`：条件式 |
| `Control`（Switch） | `variable`・`case_N` | true | `condition`：`variable == case_N`。Analyzer が組み立てる |

- `Statement` は `variable`（書き込むキー）・`operation`（`:=`・`+=` など）・`value`（式）
- `Expression` は `operation`（`Literal`・`Variable`・演算子）と `children` の木。`Variable` の `text` は Blackboard のキー
- Generator は `Code` を 1 つずつコンパイルし（条件は `script::compile_condition`、スクリプトは `script::compile_script`）、葉にする。Precondition の条件と、Switch・IfElse の `cases` も、そのノードに付く葉になる

## Generator での対応

IR を行きがけ順にたどり、実行用の `TreeDefinition::nodes`（`Node{kind, end, leaf, parameter, second_parameter}` の配列）と、葉のオブジェクトの配列にする。

| IR | `Node.kind` | `Node.leaf` が指す葉 |
| --- | --- | --- |
| `Action` | `Leaf` | 登録された種別のインスタンス。ポートはスロットにつなぐ |
| `Script`（`<Script>`） | `Leaf` | `ScriptLeaf`（`script::compile_script` の代入の列） |
| `Script`（`<Condition>`） | `Leaf` | `ConditionLeaf`（`script::compile_condition` の式の木）。純粋な葉 |
| `Constant` | `Leaf` | 定数の葉 |
| `Decorator` | `kind` | Precondition は条件の `ConditionLeaf`、独自デコレータはそのインスタンス。ほかはなし |
| `Control` | `kind` | Switch・IfElse は `cases` の `ConditionLeaf` を連続して持ち、その先頭 |

- `parameter`・`second_parameter` はそのまま `Node` に写す。組み込みのノードはクラスを持たず、`Executor` が `kind` で分岐してこの値を読む
- `end` は部分木の終わり（最後の子孫の次の位置）

## ir::Signature

Analyzer の中だけで使う、ツリーを単体で解析した結果。SubTree の呼び出し側は呼び出し先の中身を見ず、これだけで引数を検査する。`ir::Tree` には含まない。

| メンバ | 内容 |
| --- | --- |
| `keys` | ツリーのキーごとの型（`type`・C++ の型まで決まっているか `exact`）と、ツリーが書き込むか（`written`。書き込むキーにはリテラルを渡せない） |
| `root_keys` | `{@key}` で根に求めるキー |
