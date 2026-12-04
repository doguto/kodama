# kodama

ロボット向けの高速な Behavior Tree ライブラリ。BehaviorTree.CPP の設計を見直し、1tick あたりのコストを数十分の一にすることを目指す。

## 特徴

- ツリーを配列に平らに並べ、制御ノードは switch 1つで実行する（仮想関数・ノードごとの mutex・時刻取得なし）
- ポートは生成時に解決する。`In<T>` は値へのポインタを持つだけで、リテラルは生成時に1回だけ変換する。型の不一致は生成時にエラーになる
- Reactive 系ノードは、Blackboard への書き込みで「要再評価」の印が付いたときだけ、先頭の純粋な条件を評価し直す
- 実行中（Running）の経路を記録して、次の tick はその先端から再開する。長く続くアクションのコストが、ツリーの深さに関係なくなる
- 時刻は tick 中に必要になったときだけ1回取る。`Timeout`・`Delay` はスレッドを使わない
- tick は1スレッドで回す。他のスレッドからは `post()` と `wake()` で伝える
- コアはヘッダ1本で、ROS に依存しない（C++20）

## BehaviorTree.CPP との比較

![Tick latency on a typical robot tree](bench/results/tick_latency.svg)

典型的なロボットのツリー（66ノード、Reactive 条件30個、センサ値が10 tick に1回変わり、ときどき緊急停止で作業が中断される）を20万 tick 回したときの1 tick あたりの時間。WSL2（Intel Core i7-13700H）で、同じバイナリ内で両方を計測した。ほかのケースのグラフは [`bench/README.md`](bench/README.md)、数値は [`bench/results/latest.csv`](bench/results/latest.csv)。

## ビルド

```bash
# CMake 単体
cmake -S kodama -B build && cmake --build build && ctest --test-dir build

# colcon（ROS 2 Jazzy ワークスペース内）
colcon build --packages-select kodama
```

## ベンチマーク

`bench/` に BehaviorTree.CPP との比較ベンチがある（`behaviortree_cpp` が必要）。

```bash
cmake -S bench -B build-bench && cmake --build build-bench
./build-bench/bench_compare > bench/results/latest.csv
python3 bench/plot.py bench/results/latest.csv bench/results
```

## 使い方

```cpp
#include <kodama/kodama.hpp>
using namespace kodama;

struct IsTargetVisible : Leaf {
  In<bool> visible{this, "visible"};
  IsTargetVisible() { pure = true; }
  Status tick(Context&) override { return *visible ? Status::Success : Status::Failure; }
};

struct Approach : Leaf {
  In<double> speed{this, "speed", 0.5};  // 省略したら 0.5
  void start(Context&) override { /* 入ったときに1回: 目標を決める */ }
  Status tick(Context&) override { /* 指令を出す */ return Status::Running; }
  void halt() override { /* 停止 */ }
};

int main() {
  TreeBuilder builder;
  builder.register_node<IsTargetVisible>("IsTargetVisible");
  builder.register_node<Approach>("Approach");

  // 定義ファイルの検査・葉の生成・ポートの解決は、ここですべて終わる
  auto blackboard = std::make_shared<Blackboard>();
  blackboard->set("target_visible", false);
  auto tree = builder.build("trees.xml", "Main", blackboard);

  // センサのコールバック（別スレッド）から
  //   tree->post([](Blackboard& blackboard) { blackboard.set("target_visible", true); });
  //   tree->wake();

  while (true) {
    tree->tick();
    tree->sleep(std::chrono::milliseconds(10));  // wake() で即座に起きる
  }
}
```

- ポートは `In<T>` / `Out<T>` のメンバとして宣言する。`register_node<T>` は `T` を1回作ってポートの名前と型を読み、捨てる。そのためコンストラクタに副作用を持たせず、ポートの組は条件で変えない
- ハードウェアのハンドルなど外部のオブジェクトは、登録時の引数でコンストラクタに渡す（`builder.register_node<Approach>("Approach", std::ref(robot))`）。引数はコピーして持つので、参照は `std::ref` で包み、参照先を `Tree` より長く生かす
- 純粋な葉（入力が同じなら結果も同じ）はコンストラクタで `pure = true` にする
- 1つの `TreeBuilder` から、別々の Blackboard を持つ `Tree` を何個でも作れる

動かせる例は [example/](example/README.md) にある。

## ツリー定義ファイル

ツリーは XML で書く。1ファイルに複数のツリーを置き、`SubTree` で名前で呼ぶ。

```xml
<Kodama main="Main">
  <Tree id="Main">
    <ReactiveSequence>
      <IsTargetVisible visible="{target_visible}"/>
      <SubTree id="Approach" speed="0.8"/>
    </ReactiveSequence>
  </Tree>
  <Tree id="Approach">
    <Timeout milliseconds="3000">
      <Approach speed="{speed}"/>
    </Timeout>
  </Tree>
</Kodama>
```

- 要素名は制御ノード（`Sequence`・`Timeout milliseconds`・`Repeat cycles`・`Retry attempts`・`Parallel success_count failure_count` など）か、`register_node` で登録した葉の種別名。属性は葉のポートになる。`name` はノード名
- `SubTree` は構築時に展開するので、実行時のコストはない。属性は引数で、`{key}` は呼び出し側のキーにつなぎ、それ以外はリテラルとして渡す。引数にないキーは呼び出しごとの非公開キー（`Approach#1/key`）になる。`_autoremap="true"` で呼び出し側と共有、`{@key}` で根のキーを直接指す
- キーの型は、つながるポートの型・`<Variable>`・すでに Blackboard にある値・スクリプトの代入から決まる。食い違いは `trees.xml:12:7: 'goal' is int here, but string in trees.xml:8:9` のように位置付きで出る
- 未知のポート、出力ポートへのリテラル、読めないリテラル、省略できないポートの抜けも、葉を作る前にすべて位置付きで出る
- まだ Blackboard にないキーは、1つの領域にまとめて確保する

定義を読み直したいときは、新しい `Tree` を作って差し替える（いつ読み直すかはアプリ側で決める）。

```cpp
auto next = builder.build("trees.xml", "Main", blackboard);  // 失敗したら例外。古い方はそのまま
tree->halt();
tree = std::move(next);  // Blackboard は同じものを渡したので引き継がれる
```

- 文字列から作るときは `builder.build_from_text(text, "Main", blackboard)`
- CMake で `kodama_check_trees(robot FILES trees.xml)` と書くと、ビルド時に定義ファイルを検査し、誤りがあればビルドが失敗する（登録する葉を知らないので、組み込みノードの検査と構文・構造・スクリプトの検査まで）

## 独自デコレータと組み込みノード

子を1つ持つ独自ノードは `Decorator` を継承して作り、葉と同じく `register_node` で登録する。XML では子を1つ書く。

```cpp
struct Cooldown : Decorator {
  In<int> milliseconds{this, "milliseconds"};
  Clock::time_point next{};
  Status tick(Context& context, Child& child) override {
    if (!child.running() && context.now() < next) return Status::Failure;
    Status status = child.tick();          // Running 中なら続きから（深い子でも安い）
    if (status != Status::Running) next = context.now() + std::chrono::milliseconds(*milliseconds);
    return status;
  }
};
builder.register_node<Cooldown>("Cooldown");
```

- `tick` は子が Running の間も毎 tick 呼ばれる。`child.halt()` で止め、次の `child.tick()` は最初からになる
- Running 以外を返したときに子が実行中なら、自動で止める
- 省略できるポートはデフォルト値つきで宣言する（`In<int> x{this, "x", 0}`）

BT.CPP の名前もそのまま使える：`ParallelAll max_failures`（全部の子の終了を待つ）、`RetryUntilSuccessful`、`Timeout msec`・`Delay delay_msec`・`Repeat num_cycles`・`Retry num_attempts`（kodama の属性名は `milliseconds`・`cycles`・`attempts`）、`Switch2`〜（`Switch variable case_1 ...`、値が変わると実行中の子を止めて切り替える）、`AlwaysSuccess`・`AlwaysFailure`・`Sleep milliseconds`（登録不要の葉）。

## スクリプト

条件と代入を小さな式言語で書ける。

```xml
<Kodama main="Main">
  <Variable name="detected_count" type="int"/>   <!-- ツリーの外（ROS のコールバックなど）から入る変数だけ宣言する -->
  <Tree id="Main">
    <Sequence>
      <Script code="caught := detected_count; retry := 0"/>
      <Fallback>
        <Precondition if="caught == 1"> ... </Precondition>
        <Precondition if="caught == 2 &amp;&amp; retry &lt; 3"> ... </Precondition>
      </Fallback>
      <Condition if="caught &gt; 0"/>
    </Sequence>
  </Tree>
</Kodama>
```

| ノード | 動き |
| --- | --- |
| `Script code="..."` | 文を順に実行して Success |
| `Condition if="..."` | 真なら Success、偽なら Failure |
| `Precondition if="..." else="Failure"` | 子を始めるときに評価し、偽なら子を実行せず `else` を返す。子が Running の間は評価し直さない |

- 型は `int`（64bit 整数）・`float`（倍精度）・`bool`・`string`。演算子は `|| && ! == != < <= > >= + - * / % ?:`、代入は `:= = += -= *= /=`、文の区切りは `;`
- 変数は Blackboard のキー。型は代入から推論する（int に float を代入すると float に広がる）。葉のポートにつながるキーはポートの型、外から入るキーは `<Variable>` の型を使う
- 型の誤りや未定義の変数は、`build` の中の解析で `trees.xml:12:30: cannot compare int with bool` のように位置付きで出る
- 評価は型ごとに分けた命令列で、変数はスロットのポインタに解決済み。`Condition` は純粋な葉になるので、入力が変わらなければ評価自体を飛ばす

| 式 | kodama | BT.CPP |
| --- | --- | --- |
| `n == 1` | 7 ns | 82 ns |
| `a == b && c == 200 && d == 0` | 26 ns | 367 ns |
| `n := n - 1` | 8 ns | 164 ns |

## ディレクトリ構成

```
kodama/                 コア（ROS 非依存）
  include/kodama/
    core/               Status・Error・Location、文字列から値への変換
    blackboard/         スロット、Blackboard、ポート（In / Out）
    node/               葉ノードの API（Leaf・Decorator・Context）
    detail/             API ではないが、Tree のインラインの tick から使うので公開している部分
      tree/             実行用に平坦化したツリー（TreeDefinition）と Kind
      runtime/          実行（Executor・Strand）、キャッシュ、Reactive の印、post / wake
    trace/              Tracer
    tree.hpp            Tree（実行インスタンス）
    tree_builder.hpp    TreeBuilder（定義ファイルから Tree を作る入口）
    kodama.hpp          全部まとめて読むためのヘッダ
  src/                  実装と内部ヘッダ
    xml/                定義ファイル用の小さな XML パーサ
    compiler/           Analyzer・Optimizer・Generator と、その間の IR（docs/build_pipeline.md）
    script/             式言語（パーサ・意味解析・命令列）
    node/               組み込みの葉
  tools/                kodama_check（定義ファイルの検査）
  cmake/                kodama_check_trees()
  test/                 モジュールごとのテストと、参照実装との差分テスト
bench/                  BehaviorTree.CPP との比較ベンチ（特定の操作と、実用的なツリー）
example/                例のプロジェクト（配達ロボット）
docs/                   設計メモ
```

## ロードマップ

- [x] ツリー定義ファイル
- [x] SubTree
- [x] 式言語（`Script`・`Condition`・`Precondition`）
- [x] 独自デコレータの登録、`ParallelAll`・`Switch` など
- [ ] `IfThenElse`・`WhileDoElse`、独自の制御ノード（子が複数）
- [ ] ROS 2 連携パッケージ（`kodama_ros`：アクション・サービス・トピック用ノード）
- [ ] 可視化（`Tracer` → Web UI）
- [ ] 1kHz ループでのジッタ計測
- [ ] 初めて入る部分の再帰に、深さの上限チェックを入れる
