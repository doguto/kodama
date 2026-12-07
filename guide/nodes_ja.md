# ノード

[English](nodes.md) | 日本語

自作できるノードは4種類. どれも `TreeBuilder` に名前を付けて登録し、定義ファイルではその名前で書く.

| 基底クラス | 子 | 定義ファイルでの書き方 | 登録 |
| --- | --- | --- | --- |
| `Action` | なし | 要素 | `register_node` |
| `Condition` | なし | 式の中で呼ぶ | `register_condition` |
| `Decorator` | 1つ | 要素 | `register_node` |
| `Control` | 1つ以上 | 要素 | `register_node` |

## Action

ロボットに仕事をさせる葉.

```cpp
struct MoveTo : Action {
  In<std::string> goal{this, "goal"};

  void on_start() override { /* 入ったときに1回. 目標を送るなど */ }
  Status on_tick() override { return arrived() ? Status::Success : Status::Running; }
  void on_halt() override { /* Running 中に中断されたときだけ. 止めるなど */ }
};
```

- `on_start()`: Running でない状態から入ったとき、`on_tick()` の前に1回
- `on_tick()`: `Running`・`Success`・`Failure` のいずれかを返す. `Running` なら次の tick にまた呼ばれる
- `on_halt()`: `Running` の途中で `Timeout`・`While` などに中断されたとき
- `on_tick()` を呼ばれる Action は 1 tick に1つまで. 詳細は [running_ja.md](running_ja.md)

## Condition

真偽値を返す葉. `Running` を返さず、`on_start`・`on_halt` もない. ポートは `In` のみ.

```cpp
struct IsBatteryLow : Condition {
  In<double> battery{this, "battery"};
  In<double> threshold{this, "threshold"};

  bool evaluate() override { return *battery < *threshold; }
};
```

要素としては書けず、`If`・`While` などの式の中で `名前(ポート: 値, ...)` として呼ぶ.

```xml
<If if="!IsBatteryLow(battery: battery, threshold: 0.3)"> ... </If>
```

## 登録

```cpp
TreeBuilder builder;
builder.register_node<MoveTo>("MoveTo");
builder.register_condition<IsBatteryLow>("IsBatteryLow");

// 残りの引数はコンストラクタに渡る. ツリーを作るたびにコピーされるので、共有するものは std::ref で
builder.register_node<Grasp>("Grasp", std::ref(arm));
```

ポートを読み取るため、登録時にも1回コンストラクタが呼ばれる. コンストラクタに副作用を持たせない.

## 時刻

`context().now()` で tick の時刻を取得. 同じ tick の中では同じ値. `Timeout`・`Delay`・`Sleep` も同じ時計を使う.

```cpp
void on_start() override { deadline = context().now() + std::chrono::seconds(2); }
```

`context()` はコンストラクタの中では使えない.

## Decorator と Control

子の実行の仕方を変えるノード. 組み込み（[builtin_nodes_ja.md](builtin_nodes_ja.md)）で足りない場合のみ.

再帰呼び出しはせず、子に入るか・終わるかを戻り値で返す.

| 戻り値 | 意味 |
| --- | --- |
| `enter_child()`（Control は `enter_child(position)`） | 子に入る. 子が終わると `next(Status)` が呼ばれる |
| `done(status)` | 自分が `status` で終わる |
| `stay()` | `Running` のまま留まり、次の tick にまた `tick()` |

```cpp
// 子が n 回成功したら Success
struct CountSuccess : Decorator {
  In<int> count{this, "n"};
  int succeeded = 0;

  NodeResult tick() override {
    succeeded = 0;
    return enter_child();
  }

  NodeResult next(Status child_status) override {
    if (child_status == Status::Failure) return done(Status::Failure);
    if (++succeeded >= *count) return done(Status::Success);
    return enter_child();
  }
};
```

子が `Running` の間も条件を見張るなら、コンストラクタで `enable_check()` を呼び `check()` を書く. `check()` は毎 tick 子より先に呼ばれ、`Running` 以外を返すと子を中断してその Status で終わる.

```cpp
struct StopWhen : Decorator {
  In<bool> stop{this, "stop"};

  StopWhen() { enable_check(); }

  NodeResult tick() override { return *stop ? done(Status::Failure) : enter_child(); }
  Status check() override { return *stop ? Status::Failure : Status::Running; }
};
```

`halt()` を上書きすると、中断されたときに状態を戻せる.
