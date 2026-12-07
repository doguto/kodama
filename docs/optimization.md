# 最適化

## 概要

kodama は XML から木を作るときに、中間表現（`ir::Tree`）に最適化パスを通してから実行用の木を生成する。BehaviorTree.CPP（以下 BT.CPP）は XML の要素をそのままノードのインスタンスにするので、XML の構造がそのまま実行時の構造になる。

```mermaid
flowchart LR
  a[Analyzer] -- ir::Tree --> o["Optimizer<br/>入口のツリー"]
  o --> n["木の組み立て直し<br/>最適化の種類ごとの Optimizer"]
  o --> s["SlotLayoutOptimizer<br/>スロットの配置"]
  o -- ir::Tree --> g[Generator]
```

- 最適化は既定で有効。`TreeBuilder::set_optimization(false)` で止められる
- どの組み立て直しも外してよく、外しても実行結果は変わらない
- SubTree は Analyzer が展開するので、展開した木には入れ子や不要なノードができる。木の組み立て直しはこれを取り除く

## 「実行結果を変えない」の範囲

最適化の前後で同じになるもの：

- Action・独自デコレータ・独自の制御ノードの `start` / `tick` / `next` / `halt` が呼ばれる順序
- 根が返す Success / Failure の順（それまでの Running の tick 数は、下のとおり変わることがある）
- Blackboard への書き込み。キーとスロットの型も変わらず、使われなくなったキーも確保する

変わるもの：

- ノードの数と添字（`Tree::size()`・`Tree::running_path()` に見える構造）
- 届かない葉（`Sequence(..., AlwaysFailure, X)` の `X` など）は生成しない。葉のコンストラクタは副作用を持たない決まり（[build_pipeline.md](build_pipeline.md) の「ポート」）なので、生成しなくても実行は変わらない
- `Context::now()` を最初に呼ぶ位置。`Delay(0)` を外すと、時刻を取るのが後のノードになる
- 終わるまでの tick 数。1 tick に `tick()` する Action は1つまでで（[design.md](design.md) の「1 tick に Action は1つ」）、`AlwaysSuccess`・`AlwaysFailure` は Action に数えるが、定数にすると数えない。閾値が 1 の `Parallel` も Action 1つに数えるので、外すと減ることがある。どちらも減る方向にだけ変わる
- Condition の呼び出しの回数。式に副作用はないとして畳むので、`IsBatteryLow(...) && false` の呼び出しは消える

定義ファイルどおりの構造で動かしたいときは、`set_optimization(false)` にする。

## 構成

最適化は種類ごとに1つの Optimizer に分ける（ノードの種類ごとには分けない）。各 Optimizer はノード1つをその場で書き換えるだけで、木はたどらない。木をたどって Optimizer を当てるのは入口の `Optimizer` の役目。

```
src/builder/optimizer/
  optimizer.*                     入口。木を子から親へたどって下の Optimizer を当て、最後にスロットを並べる
  constant_leaf_optimizer.*       AlwaysSuccess・AlwaysFailure を定数にする
  script_fold_optimizer.*         スクリプトと条件の定数の畳み込み（実行時と同じ規則で評価する）
  literal_condition_optimizer.*   条件がリテラルの If・While を外す
  literal_branch_optimizer.*      条件がリテラルの IfElse を外す
  literal_case_optimizer.*        Switch のリテラルの case を外す
  transparent_decorator_optimizer.* 子の結果をそのまま返すデコレータを外す
  expired_timeout_optimizer.*     時間が 0 以下の Timeout を定数にする
  status_map_optimizer.*          Inverter・ForceSuccess・ForceFailure を畳む
  flatten_optimizer.*             同じ種類の Sequence 系・Fallback の入れ子を開く
  constant_child_optimizer.*      Sequence 系・Fallback の定数の子を外す
  script_merge_optimizer.*        隣り合う <Script> をまとめる
  single_child_optimizer.*        子が1つの制御ノードを外す
  slot_layout_optimizer.*         スロットの配置

src/builder/helper/
  replace_node_helper.*           定数のノードへの置き換えと問い合わせ
  expression_helper.*             式がリテラルか・リテラルの bool の値
  control_kind_helper.hpp         Sequence 系・Fallback か
```

```cpp
class Optimizer {
 public:
  Optimizer(const NodeCatalog& catalog, const Blackboard& blackboard);
  void optimize(ir::Tree& tree) const;
};

// 木の組み立て直しの各 Optimizer も同じ形
class FlattenOptimizer {
 public:
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};
```

- **分け方**：1つの Optimizer は1種類の最適化だけを行い、中でノードの種類ごとの関数に振り分けない。公開するのは `optimize()` だけ。いくつかの Optimizer で同じ処理が要るときは、`src/builder/helper/` に `xxx_helper` として切り出す
- **組み立て直し**：`optimize` は受け取ったノードを、実行結果の同じノードに書き換える。中身を変えることも、子や定数に置き換えることもある。書き換えたら `true`、当てはまらなければ何もせず `false` を返す
- **順序**：`Optimizer` は子を先に済ませてから（葉から根へ）、ノードごとに下の表の順で Optimizer を当て、どれも書き換えなくなるまで繰り返す。親から見た子はいつも組み立て直し済みなので、木は1回たどるだけで済む。組み合わせ（条件の畳み込み → `If` が外れる → 親の `Sequence` が平らになる → 止める定数より後ろが消える）は、同じノードで続けて当てることと、子から親へ結果が渡ることで起きる
- **対象**：Analyzer が渡すのは入口のツリーだけ
- **定数**：定数は `ir::Constant` だけで扱う。`AlwaysSuccess`・`AlwaysFailure`、条件がリテラルの偽になった `If`・`While`、`Timeout(<=0)`、子がなくなった `Sequence` などを `ir::Constant` にする。Generator は副作用のない、いつも同じ Status を返す `ConstantAction` にし、Action には数えない。`AlwaysSuccess` を同じ名前で登録し直すと `NodeSchema::constant` が消え、組み込みの意味では扱わない
- **ノード名**：残ったノードの名前を使う。定数は元のノードの名前と位置を持つ
- **追加**：新しい最適化は `<種類>_optimizer.*` に1つの Optimizer として書き、結果を変えない理由をヘッダに書いて、`Optimizer::rewrite` の並びに加える。ほかの Optimizer より前に当てる必要があるか（たとえば条件を畳んでから分岐を外す）で位置を決める

## 最適化の一覧

当てる順。詳しい説明は `src/builder/optimizer/` の各ヘッダ。

| Optimizer | 組み立て直し | 結果が変わらない理由 |
| --- | --- | --- |
| `ConstantLeafOptimizer` | `AlwaysSuccess` → `Success`、`AlwaysFailure` → `Failure`（定数） | どちらも副作用がなく、同じ Status を返す |
| `ScriptFoldOptimizer` | 式のリテラルだけの部分式を畳む。`x && false` → `false`、`!!x` → `x`。Condition の呼び出しは畳まないが、`IsPositive(x: a) && false` のように捨てられることはある。`<Script>` の代入の右辺と、`If`・`While`・`IfElse`・`Switch` の条件に使う | 値は実行時の評価と同じ規則で計算する。式（Condition の呼び出しを含む）に副作用はない |
| `LiteralConditionOptimizer` | `If(true, x)`・`While(true, x, loop_count=1)` → `x`、`While(true, x, loop_count=n)` → `Repeat(x, n)`、`If(false, x)`・`While(false, x)` → `else` の定数 | 子を実行するかが構築時に決まる。SubTree にリテラルを渡すと呼び出し先の変数はリテラルになるので、ここで条件が決まる |
| `LiteralBranchOptimizer` | `IfElse(true, x, y)` → `x`、`IfElse(false, x, y)` → `y` | どちらの子を実行するかが構築時に決まる |
| `LiteralCaseOptimizer` | `Switch` の偽の case は子ごと消し、真の case はその子を default にして後ろを消す。case がなくなれば default の子 | case は前から順に評価され、最初に真の case の子を選ぶ |
| `TransparentDecoratorOptimizer` | `Repeat(1)`・`Retry(1)`・`Delay(<=0)` → 子 | 子を1回実行してその結果を返す |
| `ExpiredTimeoutOptimizer` | `Timeout(<=0)` → `Failure` | 子を実行せずに Failure を返す |
| `StatusMapOptimizer` | `Inverter(Inverter(x))` → `x`、`Inverter(ForceSuccess(x))` → `ForceFailure(x)` など | `Inverter`・`ForceSuccess`・`ForceFailure` は Success / Failure の付け替えで、合成も付け替えになる |
| | `Inverter(Success)` → `Failure`、`ForceSuccess(Failure)` → `Success` など | 定数は副作用がなく Running を返さない |
| `FlattenOptimizer` | `Sequence(a, Sequence(b, c))` → `Sequence(a, b, c)`。`Sequence`・`SequenceWithMemory`・`Fallback` の、同じ種類どうしだけ | 同じ種類なら、子の実行順・止まる条件・再開位置が変わらない |
| `ConstantChildOptimizer` | `Sequence` 系・`Fallback` から続行の定数を消し、止める定数より後ろを消す。子がなくなれば続行の定数 | 続行の定数は何もしない子で、止める定数より後ろの子には届かない |
| `ScriptMergeOptimizer` | `Sequence` 系の中で隣り合う `<Script>` を1つにまとめる。`Sequence(Script a, Script b, x)` → `Sequence(Script a; b, x)`。`Fallback` ではまとめない | Script は Action の枠を使わずいつも Success を返すので、同じ tick のうちに続けて実行され、間に check も halt も入らない |
| `SingleChildOptimizer` | 子が1つの `Sequence` 系・`Fallback` → 子。`Parallel` / `ParallelAll` も、子が1つならしきい値は成功・失敗とも 1（構築時に検査する）なので外せる | 子の結果をそのまま返す |
| `SlotLayoutOptimizer` | 木の組み立て直しのあとに1回。`Blackboard` にまだないキーを、アラインメントの大きい型から1つの領域に並べる | Generator が確保する場所が変わるだけ |

例：SubTree の引数で動作を切り替えるツリー（`test/test_optimizer.cpp` の「いくつもの書き換えが重なる例」）

```xml
<Tree id="Move">
  <Variable name="enabled" type="bool"/>
  <Sequence>
    <If if="enabled" else="Failure"><Inverter><Inverter><MoveTo/></Inverter></Inverter></If>
  </Sequence>
</Tree>

<Tree id="Main">
  <Variable name="battery" type="float"/>
  <Variable name="docked" type="bool"/>
  <While if="battery &gt; 0.2 &amp;&amp; true">
    <Sequence>
      <If if="!docked" else="Failure">
        <Sequence>
          <SubTree id="Move" enabled="true"/>
          <SubTree id="Move" enabled="false"/>
        </Sequence>
      </If>
    </Sequence>
  </While>
</Tree>
```

`Main` は `While(battery > 0.2, If(!docked, Sequence(MoveTo, Failure)))` になる（展開直後の 14 ノード → 5 ノード）。条件を持つノード（`If`・`While`）は、隣り合っていてもまとめない。

## 行わない書き換え

| 書き換え | 理由 |
| --- | --- |
| 種類の違う入れ子を平らにする（`Sequence` の中の `SequenceWithMemory` など） | 失敗したときの再開位置の扱いが違い、結果が変わる |
| `Parallel` の定数の子を消す | 成功数・失敗数の数え方が変わる |
| `Repeat(n)` / `KeepRunningUntilFailure` の中の定数を畳む | 回数の数え方（`-1` なら無限ループ）を保つ必要があり、効く場面がほぼない |
| スロットを使う順に並べる | 差が誤差の範囲（キー 256〜4096 個で 0〜10%、計測の順序で逆転する）。普通の大きさのツリーはどの並びでも L1 に収まる |
| リテラルのポートの無名スロットを値ごとに共有する | 減るのはメモリだけで、tick は速くならない |
| 書き込まれない非公開キーを定数にする | キーは `Blackboard::set` や `post` で外から名前で書ける |
| 使われなくなったキーを確保しない | Blackboard の中身はユーザーから見える |

## 構築時以外の最適化

| 最適化 | どこで | 効果 |
| --- | --- | --- |
| Blackboard の静的型推論 | Analyzer（[build_pipeline.md](build_pipeline.md)） | 変数を読むときの型検査・キャストがない。型の誤りを構築時に出す |
| Blackboard の変数への直接参照 | Generator | `In<T>` / `Out<T>`・スクリプト・Condition の呼び出しはスロットへのポインタを持ち、実行時に名前で引かない |
| スロットの一括確保 | `SlotLayoutOptimizer` | 入口のツリーのキーを1つの領域にまとめて確保する |
| 実行中のノードの strand からの再開 | 実行系（[design.md](design.md)） | Running 中の深さによるコストをなくす |

## 性能

クラウド VM（Intel Xeon 2.3GHz・4 vCPU、GCC 13.3、Release ビルド）で、同じ定義ファイルを最適化なし（`set_optimization(false)`）とありで実行したときの 1 tick の平均。根が終わるたびに `initialize()` してやり直し、その時間も含む。葉は軽くして、エンジン側のコストを測る。

| ケース | 1回にかかる tick 数 | なし | あり | |
| --- | ---: | ---: | ---: | ---: |
| SubTree の展開でできた入れ子の `Sequence`（4 × 4 個の葉） | 16 | 11.9 ns | 11.1 ns | 1.1 倍 |
| 子が1つの `Sequence` を4段 | 1 | 32 ns | 7.2 ns | 4.5 倍 |
| 子が1つの `Sequence` を16段 | 1 | 161 ns | 7.2 ns | 22 倍 |
| `Inverter(Inverter(葉))` × 8 | 8 | 21 ns | 10.7 ns | 2.0 倍 |
| `Repeat(1)` + `Delay(0)` × 8 | 8 | 47 ns | 10.7 ns | 4.4 倍 |
| Running の葉の再開（`Sequence` 16段の下） | — | 5.5 ns | 5.3 ns | 変わらない |

- 効くのは、ノードに初めて入るときと、子が終わって上へ戻るとき。Running 中の再開は経路の先端から始まるので、深さに関係しない
- 1 tick に Action は1つなので、入れ子の出入りのコストは複数の tick に分かれる。そのため、SubTree の入れ子を平坦化しても1 tick あたりの差は小さい
- 構築時間は、典型的なロボットのツリー（38ノード、Condition の呼び出し60個）で最適化なし 200 µs・あり 203 µs で、ほぼ変わらない

## テスト

- `test/test_optimizer.cpp`：組み立て直しの種類ごとに、最適化前の定義と最適化後の木の形を比べる。変えてはいけない形（種類の違う入れ子、閾値が 1 でない `Parallel`、条件を持つノードの並びなど）も含む
- `test/test_reference_fuzz.cpp`：ランダムなツリーを、素朴な参照実装と、kodama の最適化なし・ありの両方で実行し、イベントログ（Action の start / tick / halt、Condition の評価、各 tick の根の Status）が一致することを確かめる。参照実装は、最適化ありのときは `AlwaysSuccess`・`AlwaysFailure` を Action に数えず、外れる `Parallel` を数えない。Condition の呼び出し・定数の葉・`If`・`While`・`IfElse`・`Switch`・`Delay`・`Timeout` も生成する
- `test/test_executor.cpp`・`test/test_generator.cpp` は、実行系と平坦化そのものを確かめるため、最適化を止めて動かす
