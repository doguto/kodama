# 最適化

## 概要

BehaviorTree.CPP（以下 BT.CPP）は、XML の要素を素直にノードのインスタンスに変換して木を作る。
kodama は XML から木を作るときに、中間表現（`ir::Module`）に最適化パスを通してから実行用の木を生成し、実行時のコストを減らす。

```mermaid
flowchart LR
  a[Analyzer] -- ir::Module --> r["TreeRewriter<br/>木の書き換え規則"] --> s["SlotLayout<br/>スロットの配置"] -- ir::Module --> g[Generator]
```

- 最適化は既定で有効。`TreeBuilder::set_optimization(false)` で止められる（後述）
- どのパス・規則も外してよく、外しても実行結果は変わらない

## 「実行結果を変えない」の範囲

最適化の前後で同じになるもの：

- 葉（登録された葉・独自デコレータ）の `start` / `tick` / `halt` が呼ばれる順序
- 各 tick の根の `Status`
- Blackboard への書き込み（キーとスロットの型も変わらない。使われなくなったキーも確保する）

変わってよいもの：

- ノードの数・名前・添字（`Tree::size()`・`Tree::names()`・`Tree::status(index)`・`Tracer` に見える構造）。これらは元々デバッグ・可視化用
- 届かない葉（`Sequence(..., AlwaysFailure, X)` の `X` など）は生成しない。葉のコンストラクタに副作用を持たせない決まり（[build_pipeline.md](build_pipeline.md) の「ポート」）なので、生成しなくても実行は変わらない
- `Context::now()` を最初に呼ぶ位置（`Delay(0)` を外すと、時刻を取るのが後のノードになる）

定義ファイルどおりの構造を Tracer で見たいときは、`set_optimization(false)` にする。

## 調査（Phase 1）

### すでにある最適化

| 最適化 | どこで | 効果 |
| --- | --- | --- |
| Blackboard の静的型推論 | Analyzer（[build_pipeline.md](build_pipeline.md)） | 変数を読むときの型検査・キャストがない。型の誤りを構築時に出す |
| Blackboard の変数への直接参照 | Generator | `In<T>` / `Out<T>`・スクリプトはスロットへのポインタを持ち、実行時に名前で引かない |
| スロットの一括確保 | Optimizer の `SlotLayout` | 入口のツリーのキーを1つの領域にまとめて確保する |
| 平坦化・実行中の経路からの再開・Reactive の差分評価・純粋な葉のメモ | Generator・実行系（[design.md](design.md)） | ノード1個あたりの固定費と、Running 中の深さによるコストをなくす |

BT.CPP にはこの段階がなく、XML の構造がそのまま実行時の構造になる。SubTree は `SubTreeNode` として残り、呼び出しごとに Blackboard の付け替えも残る。kodama では SubTree は Analyzer が展開するので、残っているのは「展開した結果の木そのものに無駄がある」ことだった。

### 候補と判断

組み込みノード（`Action` と独自デコレータ以外）は意味がコンパイラに分かっているので、結果を変えずに書き換えられる。候補を挙げ、実行系（`src/runtime/executor.cpp`）の動作と照らし合わせて判断した。

| 候補 | 判断 | 理由 |
| --- | --- | --- |
| 同じ種類の入れ子を平らにする（`Sequence(a, Sequence(b, c))`） | 採用 | SubTree の根が `Sequence` のことが多く、展開するとよくできる。`Sequence`・`SequenceWithMemory`・`Fallback`・Reactive 系それぞれ同じ種類どうしなら等価 |
| 種類の違う入れ子を平らにする（`Sequence` の中の `SequenceWithMemory` など） | 不採用 | 失敗したときの再開位置の扱いが違い、結果が変わる |
| 子が1つの `Sequence` 系・`Fallback` 系を外す | 採用 | 子の結果をそのまま返す |
| 子が1つの `Parallel` を外す | 閾値が (1, 1) のときだけ採用 | 閾値が 1 でなければ結果が変わる（`success_count=2` なら終わらない） |
| `Inverter(Inverter(x))` などの付け替えの連なりをまとめる | 採用 | `Inverter`・`ForceSuccess`・`ForceFailure` は Success / Failure の付け替えで、合成も付け替え。恒等なら両方外す |
| `Repeat(1)`・`Retry(1)`・`Delay(0)` を外す | 採用 | 子を1回実行してその結果を返すだけ |
| `Timeout(0)` を Failure の定数にする | 採用 | 子を実行せずに Failure を返す |
| 隣り合う `Condition` を `a && b` / `a \|\| b` にまとめる | 採用（`SequenceWithMemory` を除く） | 条件は副作用がなく、`&&`・`\|\|` は短絡評価。`SequenceWithMemory` は失敗した条件から再開するので、前の条件を評価し直さない |
| `Inverter(Condition(a))` → `Condition(!a)`、`ForceSuccess(Condition)` → 定数 | 採用 | 同上 |
| スクリプトの定数の畳み込み | 採用 | SubTree にリテラルを渡すと、呼び出し先の変数はリテラルになる（Blackboard のスロットを読まなくなる）。ここで条件が定数になる |
| 定数の `Precondition`・`Switch` を畳む | 採用 | 上の畳み込みと組み合わせると、SubTree の引数で切り替える分岐が構築時に決まる |
| `AlwaysSuccess`・`AlwaysFailure`・定数の条件を `Sequence` 系から消す | 採用 | 続行の定数は何もしない子で、止める定数より後ろの子には届かない |
| `Parallel` の定数の子を消す | 不採用 | 成功数・失敗数の数え方が変わる |
| `Repeat(n)` / `KeepRunningUntilFailure` の中の定数 | 不採用 | 回数の数え方（`-1` なら無限ループ）を保つ必要があり、効く場面がほぼない |
| スロットを使う順に並べる（Blackboard の局所性） | 不採用 | 下の計測で差が誤差の範囲（キー 256〜4096 個で 0〜10%、順序を変えると逆転もする）。普通の大きさのツリーはどの並びでも L1 に収まる |
| リテラルのポートの無名スロットを値ごとに共有する | 不採用 | 減るのはメモリだけで、tick は速くならない |
| 書き込まれない非公開キーを定数にする | 不採用 | キーは `Blackboard::set` や `post` で外から名前で書けるので、書き込まれないとは言えない |
| 使われなくなったキーを確保しない | 不採用 | Blackboard の中身はユーザーから見える |
| Reactive のガード部分を Optimizer で決める | 不採用 | 葉の純粋さは葉を生成するまで分からない。`Condition` はすでに純粋な葉なので、`Tree` の生成時の解析で十分 |

### 計測

クラウド VM（Intel Xeon 2.1GHz・4 vCPU、GCC 13.3、`-O2`）で、1 tick の時間を計測した。葉は軽くして、エンジン側のコストを測る。同じ定義ファイルを最適化なし（`set_optimization(false)`）とありで比べた。調査の段階では、書き換え後の形を手で書いて同じ差が出ることを確かめてから実装した。

| ケース | なし | あり | |
| --- | ---: | ---: | ---: |
| SubTree の展開でできた入れ子の `Sequence`（4 × 4 個の葉） | 177 ns | 132 ns | 1.3 倍 |
| 子が1つの `Sequence` を4段 | 41 ns | 10 ns | 4.1 倍 |
| 子が1つの `Sequence` を16段 | 355 ns | 10 ns | 35 倍 |
| `Inverter(Inverter(葉))` × 8 | 150 ns | 71 ns | 2.1 倍 |
| 連続する `Condition` × 8（入力が変わらずメモが当たる） | 87 ns | 34 ns | 2.5 倍 |
| 連続する `Condition` × 8（入力が毎回変わる） | 373 ns | 254 ns | 1.5 倍 |
| SubTree の引数がリテラルの `Precondition` × 8 | 127 ns | 75 ns | 1.7 倍 |
| `Repeat(1)` + `Delay(0)` × 8 | 207 ns | 70 ns | 3.0 倍 |
| Running の葉の再開（`Sequence` 16段の下） | 6 ns | 6 ns | 変わらない |
| ベンチマークのロボットのツリー（`bench/trees/kodama/scenarios/robot.xml`） | 91 ns | 90 ns | 変わらない |

- 効くのは「一瞬で終わる部分」を初めて評価するとき。Running 中の再開は経路の先端から始まるので、もともと深さに関係しない
- ロボットのツリーは手で平らに書いてあり、書き換える所がない
- 構築時間の増加は、66 ノードのツリーで約 10 µs（構築全体の約 6%）

## 設計（Phase 2）

### 構成

```
src/compiler/optimizer/
  optimizer.hpp        Pass と、パスを順に実行する Optimizer
  slot_layout.*        パス: スロットの配置
  tree_rewriter.*      パス: 木の書き換え。Rule の一覧を受け取って適用する
  rules/
    rules.hpp          規則の宣言と、規則ごとの「結果を変えない理由」。standard_rules()
    rule_helper.*      規則が共通で使う問い合わせ（as<T>・定数の葉か・条件か）と、ノードの作成
    <規則名>.cpp        規則ごとの実装
src/script/fold.*      スクリプトの定数の畳み込み（Program と同じ規則で評価する）
```

```cpp
// 1つの書き換え規則
class Rule {
 public:
  virtual ~Rule() = default;

  // node を書き換えたら true。呼ばれた時点で node の子孫は書き換え済み
  virtual bool apply(std::unique_ptr<ir::Node>& node) = 0;
};
```

- **パスと規則の2段**：`Pass` は `ir::Module` 全体を見る処理（スロットの配置など）、`Rule` は1つのノードとその子だけを見る局所的な書き換え。木の最適化はほとんどが局所的なので、規則として小さく書く
- **適用の順序**：`TreeRewriter` は入口のツリーを葉から根へ（後順で）たどり、各ノードで、どの規則も当てはまらなくなるまで規則を順に適用する。親を見るときには子がもう簡約されているので、規則は「子は簡約済み」として書ける。規則どうしの組み合わせ（定数の畳み込み → `Precondition` が外れる → 親の `Sequence` が平らになる → 隣り合った条件がまとまる）は、この繰り返しで自然に起きる
- **必ず止まる**：どの規則も木を小さくする（ノードを減らすか、スクリプトの式を短くする）
- **入口のツリーだけ**：Generator が使うのは入口のツリーだけなので、ほかのツリーは書き換えない
- **定数の葉は1つの形**：`AlwaysSuccess`・`AlwaysFailure` は最初にリテラルの `<Condition>` に置き換え、以降の規則は定数を「条件がリテラルの `ir::Script`」だけで扱う。`AlwaysSuccess` を同じ名前で登録し直した場合は組み込みの意味で扱わない（`NodeSchema::constant` が消える）
- **ノード名**：書き換えで残ったノードの名前を使う。まとめた条件は先頭の条件の名前と位置を持つ
- **IR の共有**：スクリプトの `Code` は `shared_ptr` なので、ほかのノードと共有していれば複製してから書き換える

### 規則を足すとき

1. `rules/rules.hpp` に `Rule` を継承したクラスを宣言し、結果を変えない理由をクラスの説明に書く
2. `rules/<規則名>.cpp` に `apply` を実装する。当てはまらなければ何もせず `false` を返す。木を小さくする書き換えだけにする
3. `standard_rules()` に加え、`CMakeLists.txt` にファイルを足す
4. `test/test_optimizer.cpp` に書き換え前後の形を、必要なら `test/test_reference_fuzz.cpp` の生成するツリーに新しい形を足す

## 規則一覧

`standard_rules()` の順に並べる。詳しい説明は `src/compiler/optimizer/rules/rules.hpp`。

| 規則 | 書き換え |
| --- | --- |
| `CanonicalizeConstantLeaves` | `AlwaysSuccess` → `Condition(true)`、`AlwaysFailure` → `Condition(false)` |
| `FoldScriptConstants` | スクリプト・条件・`Precondition`・`Switch` の case のリテラルだけの部分式を畳む。`x && false` → `false`、`!!x` → `x` |
| `FoldConstantBranches` | `Precondition(true, x)` → `x`、`Precondition(false, x)` → `else` の定数。`Switch` の定数の case を畳む。`Timeout(<=0)` → `false` |
| `RemoveTransparentDecorators` | `Repeat(1)`・`Retry(1)`・`Delay(<=0)` → 子 |
| `FuseStatusDecorators` | `Inverter(Inverter(x))` → `x`、`Inverter(ForceSuccess(x))` → `ForceFailure(x)` など |
| `FoldDecoratorIntoCondition` | `Inverter(Condition(c))` → `Condition(!c)`、`ForceSuccess(Condition)` → `true` |
| `PruneConstantChildren` | `Sequence` 系・`Fallback` 系から続行の定数を消し、止める定数より後ろを消す |
| `FlattenNestedControls` | `Sequence(a, Sequence(b, c))` → `Sequence(a, b, c)`（同じ種類だけ） |
| `MergeConditions` | 隣り合う `Condition` を `&&`（`Sequence` 系）/ `\|\|`（`Fallback` 系）でまとめる。`SequenceWithMemory` は除く |
| `CollapseSingleChild` | 子が1つの `Sequence` 系・`Fallback` 系 → 子。`Parallel` は閾値が (1, 1) のときだけ |

例：SubTree の引数で動作を切り替えるツリー

```xml
<Tree id="Step">
  <Variable name="enabled" type="bool"/>
  <Sequence>
    <Precondition if="enabled"><Inverter><Inverter><MoveTo/></Inverter></Inverter></Precondition>
  </Sequence>
</Tree>

<Tree id="Main">
  <Sequence>
    <Condition if="battery &gt; 0.2"/>
    <Sequence>
      <Condition if="!docked"/>
      <SubTree id="Step" enabled="true"/>
      <SubTree id="Step" enabled="false"/>
    </Sequence>
  </Sequence>
</Tree>
```

`Main` は `Sequence(Condition(battery > 0.2 && !docked), MoveTo, Condition(false))` になる（展開直後の 14 ノード → 4 ノード）。

## 検証

- `test/test_optimizer.cpp`：規則ごとに、書き換え前の定義と書き換え後の木の形を比べる。書き換えてはいけない形（種類の違う入れ子、`SequenceWithMemory` の条件など）も確かめる
- `test/test_reference_fuzz.cpp`：ランダムなツリーを、素朴な参照実装と、kodama の最適化なし・ありの両方で実行し、イベントログ（葉の tick / halt と根の Status）が一致することを確かめる。最適化を試すため、`Condition`・定数の葉・`Precondition`・`Delay(0)` も生成する。生成されたツリーのノードは、最適化で平均約 3 割減る
- `test/test_executor.cpp`・`test/test_generator.cpp` は、実行系と平坦化そのものを確かめるため、最適化を止めて動かす
