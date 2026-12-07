# 検査とデバッグ

[English](checking.md) | 日本語

## build 時の検査

`build` は定義ファイルを検査し、誤りがあれば `kodama::Error` を投げる. メッセージには位置が付く.

```
trees.xml:12:7: <Approach> requires port 'target'
```

検査する主なもの.

- XML の構文、未知の要素・属性
- 子の数（Decorator は1つ、Control は1つ以上、など）
- ポート名・必須のポート・リテラルが型として読めるか
- キーの型の食い違い（ポート同士・`<Variable>`・スクリプト）
- スクリプトの構文と型
- SubTree の未知の id・存在しないキー・再帰

tick 中に型やキーの誤りで失敗することはない.

## ビルド時の検査

`kodama_check_trees` で、アプリのビルド時に定義ファイルを検査. 誤りがあればアプリのビルドが失敗.

```cmake
kodama_check_trees(app FILES main.xml approach.xml)
```

- `FILES` は `build` に一緒に渡すファイルの集まり. 別々に `build` する集まりは呼び出しを分ける
- 登録したノードはアプリを動かさないと分からないので、そのポートは検査しない

コマンドとしても使える.

```sh
kodama_check main.xml approach.xml
```

## dump_ir

`build` が実際に作る木（SubTree の展開と最適化のあと）を文字列にする. 引数は `build` と同じ.

```cpp
std::cout << builder.dump_ir(sources, "Main", blackboard);
```

最適化を切って比べるには `builder.set_optimization(false)`. 最適化の内容は [`docs/optimization_ja.md`](../docs/optimization_ja.md).

## 実行中の状態

```cpp
tree->running_path();  // Running 中のノードの添字（根から先端）
tree->size();          // ノードの数
```
