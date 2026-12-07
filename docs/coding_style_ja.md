# コーディング規約

[English](coding_style.md) | 日本語

## hpp と cpp の分け方

対象は `kodama/include/` と `kodama/src/`. テスト・ベンチ・example は対象外.

hpp には宣言、関数の本体は cpp. hpp に本体を書けるのは以下のみ.

- テンプレート
- `constexpr` / `consteval` の関数
- `= default` / `= delete`、空の本体（`virtual void halt() {}`）
- メンバ初期化子のみで本体が空のコンストラクタ
- メンバ変数をそのまま返す・代入するだけのアクセサ（`blackboard() { return *blackboard_; }`・`path() { return path_; }` など）. 解参照と添字は可、関数呼び出しは不可

メンバ関数を呼ぶだけの転送（`halt() { main_.halt(); }`）、複数の文を持つ関数、自由関数（`inline` 付き）、仮想関数の実装は、短くても cpp.

### 例外

毎 tick 呼ばれる関数で、cpp に移すと `bench/` で差が出たものに限り、上記に該当しなくても hpp に記述可.

例外には `// hpp:` で始まるコメントで理由を記載（`grep "// hpp:"` で一覧化するため）.

```cpp
// hpp: 毎 tick 呼ばれる
Status tick() {
  inbox_.drain(*blackboard_);
  context_.reset_tick_context();
  return main_.tick();
}
```
