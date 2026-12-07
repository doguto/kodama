# kodama

ロボット向けの高速な Behavior Tree ライブラリ

## BehaviorTree.CPP との比較

![Tick latency on a delivery robot tree](bench/results/tick_latency.svg)

[`example/`](example/) と同じ形の配達ロボットのツリー（SubTree・`Timeout`・`Retry`・`Script`、毎 tick 確かめる条件は電池の1つ。電池が減ると作業を中断して充電に向かう）を、20万 tick 回したときの1 tick あたりの時間。

| ケース | BT.CPP | kodama | |
| --- | ---: | ---: | ---: |
| 配達ロボットのツリー（p50） | 1.1 μs | 25 ns | 44× |
| 条件30個の Reactive なツリー（p50。BT.CPP の苦手な所に寄せたストレステスト） | 5.4 μs | 44 ns | 122× |
| 深さ64の木で、Running の葉から再開 | 4.7 μs | 3.9 ns | 1215× |
| 葉1個 | 102 ns | 4.3 ns | 24× |

葉の処理は軽くして、エンジン自体のコストを比べている。実機では葉の処理（アクションの呼び出しなど）のほうが重いことが多い。WSL2（Intel Core i7-13700H）で、CPU を P コアに固定し、同じバイナリ内で両方を10回計測した中央値。ほかのケースのグラフと計測の条件は [`bench/README.md`](bench/README.md)、数値は [`bench/results/latest.csv`](bench/results/latest.csv)。

## 特徴

- 葉は2種類に分ける。XML に要素として書く `Action` と、`If`・`While` などの式の中で `IsBatteryLow(battery: battery, threshold: 0.3)` のように呼ぶ `Condition`
- 1本の実行の流れ（strand）で `tick()` する Action は 1 tick に1つまで。1 tick を制御周期1回ぶんとして扱い、tick ごとの仕事量をそろえる
- 構築時に、実行結果を変えずに木を最適化する。SubTree の展開でできた入れ子の平坦化、`Inverter(Inverter(x))` や `Repeat(1)` の除去、SubTree のリテラルの引数で決まる分岐の畳み込みなど（[`docs/optimization.md`](docs/optimization.md)）
- ポートは生成時に解決する。`In<T>` は値へのポインタを持つだけで、リテラルは生成時に1回だけ変換する。型の不一致は生成時にエラーになる
- 実行中（Running）のノードを stack に積んで、次の tick はその先端から再開する。長く続くアクションのコストが、ツリーの深さに関係なくなる。毎 tick 確かめるのは、経路上の `Timeout` と `While` だけ
- 時刻は tick 中に必要になったときだけ1回取る。`Timeout`・`Delay` はスレッドを使わない
- tick は1スレッドで回す。他のスレッドからは `post()` と `wake()` で伝える
- コアは静的ライブラリ `libkodama` 1つで、使う側は `kodama/kodama.hpp` を include するだけ。ROS に依存しない（C++20）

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

struct IsTargetVisible : Condition {
  In<bool> visible{this, "visible"};
  bool evaluate() override { return *visible; }
};

struct Approach : Action {
  In<double> speed{this, "speed", 0.5};  // 省略したら 0.5
  void on_start() override { /* 入ったときに1回: 目標を決める */ }
  Status on_tick() override { /* 指令を出す */ return Status::Running; }
  void on_halt() override { /* 停止 */ }
};

int main() {
  TreeBuilder builder;
  builder.register_condition<IsTargetVisible>("IsTargetVisible");
  builder.register_node<Approach>("Approach");

  // 定義ファイルの検査・葉の生成・ポートの解決は、ここですべて終わる
  auto blackboard = std::make_shared<Blackboard>();
  blackboard->set("target_visible", false);
  // text は trees.xml の中身。ファイルの読み込みはアプリ側で行う。最後の引数はエラーメッセージに出す名前
  auto tree = builder.build(text, "Main", blackboard, "trees.xml");

  // センサのコールバック（別スレッド）から
  //   tree->post<bool>("target_visible", true);
  //   tree->wake();

  // 根は build で用意され、最初の tick で入る。終わったツリーは止まったままなので、やり直すときは initialize() する
  while (true) {
    if (tree->tick() != Status::Running) tree->initialize();
    tree->sleep(std::chrono::milliseconds(10));  // wake() で即座に起きる
  }
}
```

- `Action` は `on_start`・`on_tick`・`on_halt` を持つ。`on_start` は Running でない状態から入ったときに `on_tick` の前に1回、`on_halt` は Running 中に外から止められたときだけ呼ばれる
- `Condition` は `bool evaluate()` だけを持つ。Running を返さず、`on_start`・`on_halt` もない。XML の要素としては書けず、式の中で呼ぶ。最適化で呼び出しが省かれることがある（`IsTargetVisible(...) && false` は `false` になる）ので、副作用を持たせない
- 時刻などの tick の情報は `context()` で読む（`context().now()`）。Generator が作ったあとで設定するので、コンストラクタの中では使えない
- ポートは `In<T>` / `Out<T>` のメンバとして宣言する。`register_node<T>` / `register_condition<T>` は `T` を1回作ってポートの名前と型を読み、捨てる。そのためコンストラクタに副作用を持たせず、ポートの組は条件で変えない
- ハードウェアのハンドルなど外部のオブジェクトは、登録時の引数でコンストラクタに渡す（`builder.register_node<Approach>("Approach", std::ref(robot))`）。引数はコピーして持つので、参照は `std::ref` で包み、参照先を `Tree` より長く生かす
- 1つの `TreeBuilder` から、別々の Blackboard を持つ `Tree` を何個でも作れる

動かせる例は [example/](example/README.md) にある。

## ツリー定義ファイル

ツリーは XML で書く。1ファイルに複数のツリーを置き、`SubTree` で名前で呼ぶ。どのツリーも `build` の入口にできる。

```xml
<Kodama>
  <Tree id="Main">
    <While if="IsTargetVisible(visible: target_visible)">
      <SubTree id="Approach" speed="0.8"/>
    </While>
  </Tree>
  <Tree id="Approach">
    <Timeout milliseconds="3000">
      <Approach speed="{speed}"/>
    </Timeout>
  </Tree>
</Kodama>
```

- 要素名は制御ノード（`Sequence`・`Timeout milliseconds`・`Repeat cycles`・`Retry attempts`・`Parallel success_count failure_count` など）か、`register_node` で登録した Action・独自デコレータ・独自の制御ノードの種別名。属性はポートになる。ノードに名前を付ける属性（BT.CPP の `name`）はなく、ノード名は要素名で決まる
- Condition は `If`・`While`・`IfElse` の `if` 属性（と `Script` の式）の中で `名前(ポート: 値, ...)` と呼ぶ。値はキー名（`{}` は付けない）か、リテラル（数値・`'文字列'`・`true`・`false`）。デフォルト値のあるポートは省略できる
- ツリーは自分のキーだけで閉じていて、1本ずつ単体で型を検査する。キーの型は、つながるポートの型・`<Variable>`・呼び出し先のツリー・スクリプトの代入から決まる。食い違いは `trees.xml:12:7: 'goal' is int here, but string in trees.xml:8:9` のように位置付きで出る
- `SubTree` は構築時に展開するので、実行時のコストはない。属性は呼び出し先のキーへの引数で、`{key}` は呼び出し側のキーに、`{@key}` は根（入口のツリー）のキーにつなぎ、それ以外はリテラルとして渡す。呼び出し先にないキーを書くとエラー。引数にないキーは呼び出しごとの非公開キー（`Approach#1/key`）になる。`_autoremap="true"` で、引数にないキーを呼び出し側の同じ名前のキーにつなぐ（`_` で始まるキーは除く）
- `@` は `SubTree` の引数でだけ使える。ツリーの中で根を直接読むと、入口によって指すものが変わるため
- `build` に渡した Blackboard にすでにあるキーとは、型を照らし合わせる
- 未知のポート、出力ポートへのリテラル、読めないリテラル、省略できないポートの抜けも、葉を作る前にすべて位置付きで出る
- まだ Blackboard にないキーは、1つの領域にまとめて確保する
- `Parallel` のしきい値は 1 から子の数まで（負の値は「子の数 + 値 + 1」）。失敗が重なって成功のしきい値に届かなくなった時点で Failure になる

定義を読み直したいときは、新しい `Tree` を作って差し替える（いつ読み直すかはアプリ側で決める）。

```cpp
auto next = builder.build(text, "Main", blackboard, "trees.xml");  // 失敗したら例外。古い方はそのまま
tree->halt();
tree = std::move(next);  // Blackboard は同じものを渡したので引き継がれる
```

- CMake で `kodama_check_trees(robot FILES trees.xml)` と書くと、ビルド時に定義ファイルを検査し、誤りがあればビルドが失敗する（登録する葉を知らないので、組み込みノードの検査と構文・構造・スクリプトの検査まで）

## 実行のしかた

- 実行中のノードを stack（strand）に積み、次の tick は先端から再開する
- tick の初めに、経路上の `Timeout`・`While` を根に近い順に確かめる。期限切れや条件が偽なら、その上を halt して結果を返す
- 1本の strand で `tick()` する Action は 1 tick に1つまで。Action が終わって次の Action に進むと、2つめは積むだけ（Running に見える）で、次の tick に `on_start` と `on_tick` が呼ばれる
- `Script` と、最適化でできた定数は Action に数えない。`AlwaysSuccess`・`AlwaysFailure`・`Sleep` は Action。最適化すると `AlwaysSuccess`・`AlwaysFailure` は定数になるので、終わるまでの tick 数が減ることがある
- `Parallel` は子ごとに別の strand を持ち、各子が 1 tick に Action を1つずつ進める。親の strand からは、`Parallel` 全体で Action 1つに数える

詳細は [`docs/design.md`](docs/design.md)。

## 独自デコレータ・独自の制御ノードと組み込みノード

子を1つ持つ独自ノードは `Decorator` を継承して作り、Action と同じく `register_node` で登録する。XML では子を1つ書く。組み込みの `Inverter`・`Repeat`・`Timeout` なども同じ `Decorator` を継承している。

```cpp
struct Cooldown : Decorator {
  In<int> milliseconds{this, "milliseconds"};
  Clock::time_point ready{};

  // 入るときに呼ばれる
  NodeResult tick() override {
    if (context().now() < ready) return done(Status::Failure);
    return enter_child();
  }

  // 子が終わったときに呼ばれる
  NodeResult next(Status child_status) override {
    ready = context().now() + std::chrono::milliseconds(*milliseconds);
    return done(child_status);
  }
};
builder.register_node<Cooldown>("Cooldown");
```

- `tick()` は `enter_child()`（子に入る）・`done(status)`（終わる）・`stay()`（Running のまま留まり、次の tick にまた `tick()` される）のどれかを返す。`next()` も同じで、`enter_child()` を返すと子に入り直す。`next()` を書かなければ子の結果をそのまま返す
- 子は親と同じ strand に積まれる。独自デコレータは Action に数えず、組み込みのデコレータと同じ tick 数で動く
- 子が Running の間も見張るなら、コンストラクタで `enable_check()` を呼び、`Status check()` を書く。毎 tick、子より先に呼ばれ、Running 以外を返すと子を halt してその Status で終わる。`enable_check()` したノードは `stay()` を返せない
- 途中で止められたときは `halt()` が呼ばれる。入る前の状態に戻す
- 子を 1 tick に何度も回すことや、実行中の子を入り直させることはできない

子を1つ以上持つ独自ノードは `Control` を継承して作る。組み込みの `Sequence`・`Fallback`・`Switch` なども同じ `Control` を継承している。

```cpp
// 前回成功した子から試す Fallback
struct StickyFallback : Control {
  size_t start = 0, tried = 0;

  NodeResult tick() override {
    tried = 0;
    return enter_child(start);
  }

  NodeResult next(Status child_status) override {
    if (child_status == Status::Success) return done(Status::Success);
    if (++tried == child_count()) return done(Status::Failure);
    start = (start + 1) % child_count();
    return enter_child(start);
  }
};
builder.register_node<StickyFallback>("StickyFallback");
```

- 書き方は `Decorator` と同じで、子には `enter_child(position)` で入る。子の数は `child_count()`
- 子は親と同じ strand に積まれ、独自の制御ノードは Action に数えない。子ごとに strand を持つ `Parallel` のようなノードは作れない
- 省略できるポートはデフォルト値つきで宣言する（`In<int> x{this, "x", 0}`）

BT.CPP の名前もそのまま使える：`ParallelAll max_failures`（全部の子の終了を待つ）、`RetryUntilSuccessful`、`Timeout msec`・`Delay delay_msec`・`Repeat num_cycles`・`Retry num_attempts`（kodama の属性名は `milliseconds`・`cycles`・`attempts`）、`Switch2`〜（`Switch variable case_1 ...`、子に入るときだけ case を評価する）、`AlwaysSuccess`・`AlwaysFailure`・`Sleep milliseconds`（登録不要の Action）。

## スクリプト

条件と代入を小さな式言語で書ける。

```xml
<Kodama>
  <Tree id="Main">
    <Variable name="detected_count" type="int"/>   <!-- 型を推論できない変数（外から入るだけの変数など）だけ宣言する -->
    <Variable name="holding" type="bool"/>
    <Sequence>
      <Script code="caught := detected_count; retry := 0"/>
      <Fallback>
        <If if="caught == 1" else="Failure"> ... </If>
        <If if="caught == 2 &amp;&amp; retry &lt; 3" else="Failure"> ... </If>
      </Fallback>
      <While if="!IsBatteryLow(battery: battery, threshold: 0.3) &amp;&amp; !holding"> ... </While>
    </Sequence>
  </Tree>
</Kodama>
```

| ノード | 動き |
| --- | --- |
| `Script code="..."` | 文を順に実行して Success |
| `If if="..." else="Success"` | 子に入るときだけ評価し、偽なら子を実行せず `else` を返す（既定は Success）。子が Running の間は評価し直さない |
| `While if="..." loop_count="-1" else="Failure"` | 子に入るときと、子が Running の間は毎 tick 子より先に評価する。偽なら子を halt して `else` を返す（既定は Failure）。子が Success なら、条件が真のうちは `loop_count` 回まで入り直し、回数に達すれば Success（既定の `-1` で無限）。子が Failure なら Failure |
| `IfElse if="..."` | 子は 2 つ（2 つでなければ構築時エラー）。子を始めるときに評価し、真なら 1 番目、偽なら 2 番目の子を実行する。選んだ子が終わるまで評価し直さない（BT.CPP の `IfThenElse` と同じ） |

- 型は `int`（64bit 整数）・`float`（倍精度）・`bool`・`string`。演算子は `|| && ! == != < <= > >= + - * / % ?:`、代入は `:= = += -= *= /=`、文の区切りは `;`
- 変数は Blackboard のキー。型は代入から推論する（int に float を代入すると float に広がる）。Action・Condition のポートにつながるキーはポートの型、外から入るキーは `<Variable>` の型を使う
- Condition の呼び出しは bool の式で、`!`・`&&`・`||` と組み合わせられる
- `<Variable>` は `<Tree>` の先頭に書き、そのツリーのキーを宣言する。`initial_value` は、そのキーが非公開キーになるときと入口のときに使い、呼び出し側のキーにつながるときは呼び出し側の初期値を使う
- 型の誤りや未定義の変数、未登録の Condition は、`build` の中の解析で `trees.xml:12:30: cannot compare int with bool` のように位置付きで出る
- 式は構築時に、型の決まったノードの木にコンパイルする。変数はスロットのポインタに解決済みで、評価中は型を調べない
- BT.CPP の `ReactiveSequence`・`ReactiveFallback`・`<Condition>`・`Precondition` に当たる要素はない。毎 tick 確かめる条件は `While`、入るときだけの条件は `If` で書く

条件の評価は、BT.CPP の `ReactiveSequence` に条件ノードを並べるのに比べて 70〜100 倍速い（条件16個で BT.CPP 2.5 μs、kodama の `While` で 34 ns。[`bench/README.md`](bench/README.md) の「条件の評価」）。


## ロードマップ

- [x] ツリー定義ファイル
- [x] SubTree
- [x] 式言語（`Script`・`If`・`While`・`IfElse`、式の中の Condition の呼び出し）
- [x] 独自デコレータ・独自の制御ノードの登録、`ParallelAll`・`Switch` など
- [ ] `WhileDoElse`、独自の制御ノード（子が複数）
- [ ] ROS 2 連携パッケージ（`kodama_ros`：アクション・サービス・トピック用ノード）
- [ ] 可視化（状態変化の通知 → Web UI）
- [ ] 1kHz ループでのジッタ計測
