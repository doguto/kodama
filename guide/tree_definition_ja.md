# 定義ファイル

[English](tree_definition.md) | 日本語

## 構成

```xml
<Kodama>
  <Tree id="Main">
    <Variable name="battery" type="float" initial_value="1.0"/>
    <Sequence>
      ...
    </Sequence>
  </Tree>
  <Tree id="Approach">
    ...
  </Tree>
</Kodama>
```

- `<Tree>` は `<Variable>` を0個以上並べたあと、ノードを1つ
- 入口のツリーは `build` の第2引数で指定
- ノードは組み込み（[builtin_nodes_ja.md](builtin_nodes_ja.md)）か、登録した名前

## Variable

キーの型を宣言. ポートや代入から型が決まるキーには不要で、外から `post` されるキーのように型を推論できない場合に使う.

```xml
<Variable name="detected_count" type="int"/>
<Variable name="holding" type="bool" initial_value="false"/>
```

- `type`: `int`・`float`・`bool`・`string`
- `initial_value`: `build` 時の値. 渡した Blackboard にすでに値があればそちらを優先

## SubTree

別のツリーを呼ぶ. `build` で展開されるので、実行時のコストはない.

```xml
<Tree id="Main">
  <SubTree id="Approach" speed="0.8" target="{goal}"/>
</Tree>
<Tree id="Approach">
  <Approach speed="{speed}" target="{target}"/>
</Tree>
```

呼び出し先のキーは呼び出しごとに閉じる. 外とつなぐには引数で渡す.

| 書き方 | 意味 |
| --- | --- |
| `target="{goal}"` | 呼び出し先の `target` を呼び出し元の `goal` につなぐ |
| `speed="0.8"` | 呼び出し先の `speed` にリテラルを渡す. 呼び出し先が書き込むキーには不可 |
| 指定なし | 呼び出しごとの非公開キー |
| `_autoremap="true"` | 指定のないキーを同名のキーにつなぐ. `_` で始まるキーは除く |

- 呼び出し先にないキーを渡すと `build` でエラー
- 再帰呼び出しは `build` でエラー

### @ キー

SubTree の引数に `{@key}` と書くと、どの深さからでも入口のツリーの `key` につながる.

```xml
<Tree id="Main">
  <SubTree id="Work"/>
</Tree>
<Tree id="Work">
  <SubTree id="Recharge" battery="{@battery}"/>
</Tree>
<Tree id="Recharge">
  <Charge battery="{battery}" target="0.9"/>
</Tree>
```

SubTree の引数以外では使えない.

## 複数ファイル

`build` に渡したファイルは1つの集まり. SubTree はファイルをまたいで呼べ、ツリーの `id` は全ファイルで一意.

```cpp
auto tree = builder.build({{main_text, "main.xml"}, {approach_text, "approach.xml"}}, "Main");
```

ファイルの読み込みはアプリ側. 2つめの値はエラーメッセージに出すファイル名.
