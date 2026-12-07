# スクリプト

[English](script.md) | 日本語

条件と代入を書く小さな式言語. 型は `build` で検査.

## 書ける場所

| 場所 | 中身 |
| --- | --- |
| `<Script code="...">` | 代入文. `;` 区切り. 常に `Success` |
| `<If if="...">`・`<While if="...">`・`<IfElse if="...">` | 条件式 |
| `<Switch variable="..." case_1="...">` | `variable` のキーと各 `case_N` の値を比較 |

```xml
<Script code="retry := 0; target := 'dock'"/>
<If if="retry &lt; 3 &amp;&amp; !holding"> ... </If>
```

XML の属性の中なので、`<` は `&lt;`、`&` は `&amp;` と書く.

## 型

| 型 | リテラル | Blackboard の型 |
| --- | --- | --- |
| int | `3` | `int64_t`（`int32_t`・`uint32_t` も可） |
| float | `0.5`・`1e-3` | `double`（`float` も可） |
| bool | `true`・`false` | `bool` |
| string | `'dock'`・`"dock"` | `std::string` |

それ以外の型のキーはスクリプトから使えない.

キーの型は、ポートの型・`<Variable>`・代入する値から推論. どこからも決まらないキーはエラーになるので `<Variable>` で宣言.

## 演算子

優先順位の低い順.

| 演算子 | 備考 |
| --- | --- |
| `c ? a : b` | |
| `\|\|` | bool のみ |
| `&&` | bool のみ |
| `==` `!=` | 同じ型同士か、数値同士 |
| `<` `<=` `>` `>=` | 数値のみ |
| `+` `-` | 数値のみ |
| `*` `/` `%` | `%` は int のみ |
| `!` `-`（単項） | |

int と float の演算は float.

## 代入

```
x := 1; y += 2
```

`:=` と `=` は同じ. 複合代入は `+=`・`-=`・`*=`・`/=`. int を float のキーに代入するのは可. 逆は不可.

## Condition の呼び出し

登録した Condition は `名前(ポート: 値, ...)` で呼ぶ. 値はキーかリテラル.

```xml
<While if="!IsBatteryLow(battery: battery, threshold: 0.3)"> ... </While>
```

引数の型はポートの型で検査. 結果は bool.
