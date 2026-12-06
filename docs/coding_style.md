# コーディング規約

## hpp と cpp の分け方

`kodama/include/` と `kodama/src/` に適用する。テスト・ベンチ・example は対象外。

hpp には宣言を書き、関数の本体は cpp に書く。hpp に本体を書いてよいのは次のものだけ。

- テンプレート
- `constexpr` / `consteval` の関数
- `= default` / `= delete`、空の本体（`virtual void halt() {}`）
- メンバ初期化子だけで本体が空のコンストラクタ
- メンバ変数をそのまま返す・代入するだけのアクセサ（`blackboard() { return *blackboard_; }`・`status(index) { return status_[index]; }`・`set_tracer()` など）。解参照と添字は含み、関数の呼び出しは含まない

メンバの関数を呼ぶだけの転送（`halt() { main_.halt(); }`）、複数の文を持つ関数、自由関数（`inline` を付けたもの）、仮想関数の実装は、短くても cpp に書く。

### 例外

速度のために、上に当てはまらない関数を hpp に書くことがある。毎 tick 呼ばれる関数で、cpp に移すと `bench/` で差が出たものに限る。

例外には `// hpp:` で始まるコメントで理由を書く。`grep "// hpp:"` で一覧できるようにするため。

```cpp
// hpp: 毎 tick 呼ばれる
Status tick() {
  inbox_.drain(*blackboard_);
  context_.reset_tick_context();
  return main_.tick();
}
```
