# 最適化

## 概要

kodama は XML から木を作るときに、中間表現（`ir::Tree`）に最適化パスを通してから実行用の木を生成する。BehaviorTree.CPP（以下 BT.CPP）は XML の要素をそのままノードのインスタンスにするので、XML の構造がそのまま実行時の構造になる。

```mermaid
flowchart LR
  a[Analyzer] -- ir::Tree --> o["Optimizer<br/>入口のツリー"]
  o --> n["NodeOptimizer<br/>木の組み立て直し"]
  o --> s["SlotLayoutOptimizer<br/>スロットの配置"]
  o -- ir::Tree --> g[Generator]
```

- 最適化は既定で有効。`TreeBuilder::set_optimization(false)` で止められる
- どの組み立て直しも外してよく、外しても実行結果は変わらない
- SubTree は Analyzer が展開するので、展開した木には入れ子や不要なノードができる。NodeOptimizer はこれを取り除く

## 「実行結果を変えない」の範囲

最適化の前後で同じになるもの：

- 葉（登録された葉・独自デコレータ）の `start` / `tick` / `halt` が呼ばれる順序
- 各 tick の根の `Status`
- Blackboard への書き込み。キーとスロットの型も変わらず、使われなくなったキーも確保する

変わるもの：

- ノードの数・名前・添字（`Tree::size()`・`Tree::names()`・`Tree::status(index)`・`Tracer` に見える構造）。どれもデバッグ・可視化用
- 届かない葉（`Sequence(..., AlwaysFailure, X)` の `X` など）は生成しない。葉のコンストラクタは副作用を持たない決まり（[build_pipeline.md](build_pipeline.md) の「ポート」）なので、生成しなくても実行は変わらない
- `Context::now()` を最初に呼ぶ位置。`Delay(0)` を外すと、時刻を取るのが後のノードになる

定義ファイルどおりの構造を Tracer で見たいときは、`set_optimization(false)` にする。

## 構成

`Optimizer` が大分類の Optimizer（`NodeOptimizer`・`SlotLayoutOptimizer`）を並べて呼ぶ。木の組み立て直しは Analyzer と同じく、ノード → ノードの種類ごと、と分ける。

```
src/builder/optimizer/
  optimizer.*                入口。入口のツリーの木を NodeOptimizer で組み立て直し、スロットを SlotLayoutOptimizer で並べる
  node_optimizer.*           ノードを種類ごとの Optimizer に振り分ける
  node/
    action_optimizer.*       登録されたノード
    script_optimizer.*       <Script> / <Condition>
    decorator_optimizer.*    Precondition 以外のデコレータ
    precondition_optimizer.* Precondition
    control_optimizer.*      Switch・IfElse 以外の制御ノード
    switch_optimizer.*       Switch
    if_else_optimizer.*      IfElse
  slot_layout_optimizer.*    スロットの配置
  script_fold_optimizer.*    スクリプトの定数の畳み込み（実行時と同じ規則で評価する）
  condition_helper.*         定数・条件の問い合わせ
  replace_node_helper.*      定数・条件のノードへの置き換え
```

```cpp
class Optimizer {
 public:
  Optimizer(const NodeCatalog& catalog, const Blackboard& blackboard);
  void optimize(ir::Tree& tree) const;
};

// node/ の各 Optimizer も同じ形
class NodeOptimizer {
 public:
  explicit NodeOptimizer(const NodeCatalog& catalog);
  std::unique_ptr<ir::Node> optimize(std::unique_ptr<ir::Node> node) const;
};
```

- **組み立て直し**：`optimize` はノードを受け取り、実行結果の同じ部分木を返す。受け取ったノードをそのまま返すことも、子や別のノードを返すこともある
- **順序**：各 Optimizer は、先に子を `NodeOptimizer` で組み立て直してから自分を組み立て直す（葉から根へ）。親から見た子はいつも組み立て直し済みなので、1回たどるだけで済む。組み合わせ（定数の畳み込み → `Precondition` が外れる → 親の `Sequence` が平らになる → 隣り合った条件がまとまる）は、子から親へ結果が渡ることで起きる
- **対象**：Analyzer が渡すのは入口のツリーだけ
- **定数**：定数は `ir::Constant` だけで扱う。`AlwaysSuccess`・`AlwaysFailure` も、条件がリテラルになった `<Condition>` も `ir::Constant` にする。Generator は副作用のない、いつも同じ Status を返す葉にする。`AlwaysSuccess` を同じ名前で登録し直すと `NodeSchema::constant` が消え、組み込みの意味では扱わない
- **ノード名**：残ったノードの名前を使う。まとめた条件は先頭の条件の名前と位置を持つ
- **IR の共有**：スクリプトの `Code` は `shared_ptr` なので、ほかのノードと共有していれば複製してから畳む
- **追加**：ノードの種類ごとの変形は `node/<種類>_optimizer.cpp` に書き、結果を変えない理由をヘッダに書く。新しい種類のノードは `NodeOptimizer` で振り分ける

## ノードごとの組み立て直し

詳しい説明は `src/builder/optimizer/node/` の各ヘッダ。

| Optimizer | 組み立て直し | 結果が変わらない理由 |
| --- | --- | --- |
| `ActionOptimizer` | `AlwaysSuccess` → `Success`、`AlwaysFailure` → `Failure`（定数） | どちらも副作用がなく、同じ Status を返す純粋な葉 |
| `ScriptOptimizer` | スクリプト・条件のリテラルだけの部分式を畳む。`x && false` → `false`、`!!x` → `x`。条件がリテラルになれば定数 | 値は実行時の評価と同じ規則で計算する。式に副作用はない。SubTree にリテラルを渡すと呼び出し先の変数はリテラルになるので、ここで条件が定数になる |
| `PreconditionOptimizer` | 条件を畳む。`Precondition(true, x)` → `x`、`Precondition(false, x)` → `else` の定数 | 子を実行するかが構築時に決まる |
| `IfElseOptimizer` | 条件を畳む。`IfElse(true, x, y)` → `x`、`IfElse(false, x, y)` → `y` | どちらの子を実行するかが構築時に決まる |
| `SwitchOptimizer` | case を畳む。偽の case は子ごと消し、真の case はその子を default にして後ろを消す。case がなくなれば default の子 | case は前から順に評価され、最初に真の case の子を選ぶ |
| `DecoratorOptimizer` | `Repeat(1)`・`Retry(1)`・`Delay(<=0)` → 子 | 子を1回実行してその結果を返す |
| | `Timeout(<=0)` → `Failure` | 子を実行せずに Failure を返す |
| | `Inverter(Inverter(x))` → `x`、`Inverter(ForceSuccess(x))` → `ForceFailure(x)` など | `Inverter`・`ForceSuccess`・`ForceFailure` は Success / Failure の付け替えで、合成も付け替えになる |
| | `Inverter(Condition(c))` → `Condition(!c)`、`ForceSuccess(Condition)` → `Success`、`Inverter(Success)` → `Failure` | `Condition`・定数は副作用がなく Running を返さない |
| `ControlOptimizer` | 1. `Sequence(a, Sequence(b, c))` → `Sequence(a, b, c)`。`Sequence`・`SequenceWithMemory`・`Fallback`・Reactive 系の、同じ種類どうしだけ | 同じ種類なら、子の実行順・止まる条件・再開位置が同じ |
| | 2. `Sequence` 系・`Fallback` 系から続行の定数を消し、止める定数より後ろを消す。子がなくなれば続行の定数 | 続行の定数は何もしない子で、止める定数より後ろの子には届かない。止める定数は `SequenceWithMemory` の再開位置になるので残す |
| | 3. 隣り合う `Condition` を `&&`（`Sequence` 系）/ `\|\|`（`Fallback` 系）でまとめる。止める定数の前の `Condition` は消す | 条件は副作用がなく、`&&`・`\|\|` は短絡評価。止める定数の前の条件は、真でも偽でも結果が止める定数と同じ |
| | 4. 子が1つの `Sequence` 系・`Fallback` 系 → 子。`Parallel` / `ParallelAll` は閾値が成功・失敗とも 1 のときだけ | 子の結果をそのまま返す |
| `SlotLayoutOptimizer` | `Blackboard` にまだないキーを、アラインメントの大きい型から1つの領域に並べる | Generator が確保する場所が変わるだけ |

例：SubTree の引数で動作を切り替えるツリー

```xml
<Tree id="Move">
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
      <SubTree id="Move" enabled="true"/>
      <SubTree id="Move" enabled="false"/>
    </Sequence>
  </Sequence>
</Tree>
```

`Main` は `Sequence(Condition(battery > 0.2 && !docked), MoveTo, Failure)` になる（展開直後の 14 ノード → 4 ノード）。

## 行わない書き換え

| 書き換え | 理由 |
| --- | --- |
| 種類の違う入れ子を平らにする（`Sequence` の中の `SequenceWithMemory` など） | 失敗したときの再開位置の扱いが違い、結果が変わる |
| `SequenceWithMemory` の隣り合う `Condition` をまとめる | 失敗した条件から再開し、前の条件を評価し直さない |
| 閾値が 1 でない、子が1つの `Parallel` を外す | 結果が変わる（`success_count=2` なら終わらない） |
| `Parallel` の定数の子を消す | 成功数・失敗数の数え方が変わる |
| `Repeat(n)` / `KeepRunningUntilFailure` の中の定数を畳む | 回数の数え方（`-1` なら無限ループ）を保つ必要があり、効く場面がほぼない |
| スロットを使う順に並べる | 差が誤差の範囲（キー 256〜4096 個で 0〜10%、計測の順序で逆転する）。普通の大きさのツリーはどの並びでも L1 に収まる |
| リテラルのポートの無名スロットを値ごとに共有する | 減るのはメモリだけで、tick は速くならない |
| 書き込まれない非公開キーを定数にする | キーは `Blackboard::set` や `post` で外から名前で書ける |
| 使われなくなったキーを確保しない | Blackboard の中身はユーザーから見える |
| Reactive のガード部分を Optimizer で決める | 葉の純粋さは葉を生成するまで分からない。`Condition` は純粋な葉なので、`Tree` の生成時の解析で扱える |

## 構築時以外の最適化

| 最適化 | どこで | 効果 |
| --- | --- | --- |
| Blackboard の静的型推論 | Analyzer（[build_pipeline.md](build_pipeline.md)） | 変数を読むときの型検査・キャストがない。型の誤りを構築時に出す |
| Blackboard の変数への直接参照 | Generator | `In<T>` / `Out<T>`・スクリプトはスロットへのポインタを持ち、実行時に名前で引かない |
| スロットの一括確保 | `SlotLayoutOptimizer` | 入口のツリーのキーを1つの領域にまとめて確保する |
| 平坦化・実行中の経路からの再開・Reactive の差分評価・純粋な葉のメモ | Generator・実行系（[design.md](design.md)） | ノード1個あたりの固定費と、Running 中の深さによるコストをなくす |

## 性能

クラウド VM（Intel Xeon 2.1GHz・4 vCPU、GCC 13.3、`-O2`）で、同じ定義ファイルを最適化なし（`set_optimization(false)`）とありで実行したときの 1 tick の時間。葉は軽くして、エンジン側のコストを測る。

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

- 効くのは「一瞬で終わる部分」を初めて評価するとき。Running 中の再開は経路の先端から始まるので、深さに関係しない
- ロボットのツリーは平らに書いてあり、書き換える所がない
- 構築時間の増加は、66 ノードのツリーで 15 µs 以下（構築全体の 1 割未満）

## テスト

- `test/test_optimizer.cpp`：組み立て直しの種類ごとに、最適化前の定義と最適化後の木の形を比べる。変えてはいけない形（種類の違う入れ子、`SequenceWithMemory` の条件など）も含む
- `test/test_reference_fuzz.cpp`：ランダムなツリーを、素朴な参照実装と、kodama の最適化なし・ありの両方で実行し、イベントログ（葉の tick / halt と根の Status）が一致することを確かめる。`Condition`・定数の葉・`Precondition`・`IfElse`・`Delay(0)` も生成する。生成されたツリーのノードは、最適化で平均約 3 割減る
- `test/test_executor.cpp`・`test/test_generator.cpp` は、実行系と平坦化そのものを確かめるため、最適化を止めて動かす
