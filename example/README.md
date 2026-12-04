# 例: 配達ロボット

コンベアで荷物を拾って棚へ運ぶロボット。電池が減ったら、途中でも充電に割り込む。実機の代わりに `World` とセンサスレッドで動く（C++20、kodama 以外の依存なし）。

```bash
cd example
cmake -B build && cmake --build build
./build/delivery_robot    # 5個運んだら終わる（数秒）
```

| ファイル | 内容 |
| --- | --- |
| `trees/delivery.xml` | ツリー定義（`SubTree`・`Var`・`Script`・`Condition`・Reactive な割り込み） |
| `src/nodes.hpp` | 葉ノード（純粋な条件、Running を返すアクション、`halt`、出力ポート、外部オブジェクトの受け渡し） |
| `src/main.cpp` | 葉の登録、`TreeBuilder::build` でのツリーの生成、tick ループ、別スレッドからの `post()` / `wake()` |
| `CMakeLists.txt` | kodama のリンクと、`kodama_check_trees()` によるビルド時の検査 |

割り込みのとき、新しいアクションの最初の `tick` は、止められるアクションの `halt` より先に呼ばれる（出力でも `-> dock` の後に `conveyor: interrupted` が出る）。同じ機構を動かすアクションでは、`halt` が新しい指令まで止めてしまわないようにする。
