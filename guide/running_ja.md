# 実行

[English](running.md) | 日本語

## tick ループ

```cpp
auto tree = builder.build(sources, "Main", blackboard);

while (running) {
  if (tree->tick() != Status::Running) tree->initialize();
  tree->sleep(std::chrono::milliseconds(10));
}
tree->halt();
```

| メソッド | 動き |
| --- | --- |
| `tick()` | 1周期分進める. `Running`・`Success`・`Failure` を返す |
| `initialize()` | 終わったツリーを最初から始め直す. `build` 直後は不要 |
| `halt()` | 実行中のノードを中断（Action の `on_halt()`）して止める |
| `sleep(duration)` | 待つ. `wake()` されたら途中で戻り `true` |

終わったツリーは `initialize()` するまで止まったまま.

## 1 tick に Action は1つ

`on_tick()` を呼ばれる Action は 1 tick に1つまで. Action が `Success` を返して次の Action に進む場合、次の Action は次の tick に開始. 1 tick を制御周期の1回分として、tick ごとの仕事量を揃えるため.

`Script`・`AlwaysSuccess`・`AlwaysFailure` は数えない. `Parallel` の子は子ごとに数える.

## 別スレッドからの書き込み

tick するのは1スレッドのみ. Blackboard に他スレッドから触れるのは禁止で、代わりに `post` で送る.

```cpp
// センサのコールバックなど
tree->post<double>("battery", level);
tree->wake();
```

- 書き込みは次の `tick()` の先頭で反映
- 型は明示. キーの型と一致させる
- `wake()` で `sleep` 中のループをすぐに起こす
- `post`・`wake` はロックを取らない

## ツリーの差し替え

定義ファイルを読み直して作り直す. `build` が失敗しても例外が出るだけで、元のツリーはそのまま.

```cpp
auto next = builder.build(sources, "Main", blackboard);
tree->halt();
tree = std::move(next);
```

同じ Blackboard を渡せば値を引き継ぐ.

## 仮想時計

シミュレーションやテストでは時計を差し替え.

```cpp
static Clock::time_point simulated_time;
tree->set_clock([](void*) { return simulated_time; }, nullptr);
```

`Timeout`・`Delay`・`Sleep`・`context().now()` がこの時計を使う.

## 例外

Action・Condition が投げた例外は `tick()` の外へそのまま伝播. ツリーの状態の整合性は保証しないので、作り直す.
