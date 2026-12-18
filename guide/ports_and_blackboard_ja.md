# ポートと Blackboard

[English](ports_and_blackboard.md) | 日本語

ノード間の値の受け渡しは Blackboard（キーと値の表）経由. ノードはポートを宣言し、定義ファイルでポートとキーを結ぶ.

## ポートの宣言

```cpp
struct Approach : Action {
  In<double> speed{this, "speed", 0.5};  // 省略したら 0.5
  In<std::string> target{this, "target"};  // 必須
  Out<bool> arrived{this, "arrived"};
  ...
};
```

- `In<T>`: 読み取り. `*speed`・`speed->`・`speed.get()`
- `Out<T>`: 書き込み. `arrived.set(true)`
- ポートの解決は `build` で完了. tick 中にキーを名前で引くことはない

## 定義ファイルでの指定

```xml
<Approach speed="0.8" target="{goal}" arrived="{done}"/>
```

| 書き方 | 意味 |
| --- | --- |
| `speed="0.8"` | リテラル. `build` で一度だけ変換 |
| `target="{goal}"` | Blackboard のキー `goal` |

- `Out` には `{key}` が必須
- 同じキーを別の型のポートで使うと `build` でエラー
- 宣言にないポート名、既定値のないポートの省略も `build` でエラー

## 決まったキーを使う

定義ファイルに書かず、C++ でキーを決めて結ぶ.

```cpp
struct Localize : Action {
  Use<Pose> pose{this, "robot_pose"};
  ...
};

struct Approach : Action {
  ReadonlyUse<Pose> pose{this, "robot_pose"};
  ...
};
```

- `Use<T>` は読み書き. `In<T>` の読み取りと `Out<T>` の書き込みの両方が使える
- `ReadonlyUse<T>` は読み取りだけ. `In<T>` と同じ使い方. Condition が使えるのはこちらだけ
- 属性に `{robot_pose}` と書いたポートと同じ扱い. 型の照合も `build` で行う
- SubTree の中ではほかのキーと同じく付け替わる. 呼び出し側の `robot_pose="{pose}"` や `_autoremap` でつなぐ
- キーを `@robot_pose` と書くと、どの深さの SubTree からでも根の `robot_pose` を指す（XML の `{@key}` と同じ）. 引数で渡さなくてよい. ロボットに1つしかない値に使う
- 定義ファイルの属性では指せない. ポートと同じ名前のキーも宣言できる

## 独自型

リテラルで書けるのは `std::string`・数値・`bool`（`true`/`false`/`1`/`0`）. 独自型は `Parse` を特殊化.

```cpp
struct Position { double x, y; };

template <>
struct kodama::Parse<Position> {
  static Position from(std::string_view text) {  // "1.0;2.0"
    auto separator = text.find(';');
    return {parse_value<double>(text.substr(0, separator)), parse_value<double>(text.substr(separator + 1))};
  }
};
```

`Parse` のない型も `{key}` なら受け渡し可能.

## Blackboard

`build` に渡すと初期値を入れられ、ツリーの外から読める.

```cpp
auto blackboard = std::make_shared<Blackboard>();
blackboard->set("goal", std::string("dock"));

auto tree = builder.build(sources, "Main", blackboard);
tree->blackboard().get<bool>("done");
```

- 省略すると `build` が新しく作る
- tick スレッド以外から触れるのは禁止. 他スレッドからは `Tree::post`（[running_ja.md](running_ja.md)）
- `<Variable>` の型と C++ の型の対応は `int` → `int64_t`、`float` → `double`、`bool` → `bool`、`string` → `std::string`

## 変化の検出

`In::version()` は値が書かれるたびに増える. 前回から変わったかの判定に.

```cpp
if (goal.version() != last_version) { last_version = goal.version(); replan(); }
```

`Out::reference()` で直接書き換えた場合は、`touch()` で version を上げる.
