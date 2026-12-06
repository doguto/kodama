# 例: 配達ロボット

コンベアで荷物を拾って棚へ運ぶロボット。電池が減ったら、途中でも充電に割り込む。実機の代わりに `World` とセンサスレッドで動く（C++20、kodama 以外の依存なし）。

```bash
cd example
cmake -B build && cmake --build build
./build/delivery_robot    # 5個運んだら終わる（数秒）
```

| ファイル | 内容 |
| --- | --- |
| `trees/delivery.xml` | ツリー定義（`SubTree`・`Variable`・`Script`・`If`・`While` による割り込み・式の中の条件の呼び出し） |
| `src/nodes.hpp` | 葉ノード（`Condition`、Running を返す `Action`、`halt`、出力ポート、外部オブジェクトの受け渡し） |
| `src/main.cpp` | 葉の登録（`register_node` と `register_condition`）、`TreeBuilder::build` でのツリーの生成、tick ループ、別スレッドからの `post()` / `wake()` |
| `CMakeLists.txt` | kodama のリンクと、`kodama_check_trees()` によるビルド時の検査 |

割り込みのとき、止められるアクションの `halt` が先に呼ばれ、そのあとで新しいアクションに入る（出力でも `conveyor: interrupted` などの後に `-> dock` が出る）。1 tick に `tick()` されるアクションは1つなので、`halt` と新しい指令が同じ tick に重なっても、新しいアクションの `tick` は1回だけになる。
