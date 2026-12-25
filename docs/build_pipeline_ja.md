# 構築パイプライン

[English](build_pipeline.md) | 日本語

定義ファイルから `Tree` を生成する流れ.

```mermaid
flowchart TD
  P[XmlParser] -- xml::Element --> A[Analyzer]
  A -- ir::Tree --> O[Optimizer]
  O -- ir::Tree --> G[Generator]
  G -- Tree --> done((実行))
```

| 段階 | 入力 → 出力 | 責務 | ソース |
| --- | --- | --- | --- |
| XmlParser | テキスト → `xml::Element` | XML の構文解析 | `src/builder/parser/` |
| Analyzer | `xml::Element` → `ir::Tree` | 構文・構造の検査、SubTree の展開、ポートの検査、スクリプトの解析、型推論 | `src/builder/analyzer/` |
| Optimizer | `ir::Tree` → `ir::Tree` | 実行結果を変えない最適化（[optimization_ja.md](optimization_ja.md)） | `src/builder/optimizer/` |
| Generator | `ir::Tree` → `Tree` | スロット確保、実行時ノードの生成とポート接続、式のコンパイル | `src/builder/generator/` |

公開されるのは `TreeBuilder` のみ. 各段階と中間表現は内部実装.

## エラー

- すべて `kodama::Error` で、`file:line:column` 付き
- 定義ファイルの誤りは Analyzer ですべて検出. 後段は登録種別の生成時の誤り以外を報告しない
- tick 中には発生しない

## 中間表現（IR）

Analyzer が入口のツリーから生成する、SubTree 展開済みの木（`src/builder/ir/`）. 階層構造のまま保持し、Optimizer での書き換えを容易に.

- ノードは種類毎に1つの型（`Repeat`・`Parallel`・`Switch` 等）で、その種類のパラメータだけを持つ. パラメータの無い組み込みは `Decorator`・`Control` にまとめて `kind` で区別
- 子を持つ型は `SingleChildNode`（子1つ）か `MultipleChildrenNode`（子1つ以上）を継承. 子の数は型で保証
- 種類毎の処理は `Visitor` で実装. 種類を足すと、対応していない処理はコンパイルエラー
- Condition はノードにならず、式（`src/script/ast/`）の中の呼び出し
- 各ノードは元ファイルの位置を保持し、どの段階のエラーにも位置を出力
- `TreeBuilder::dump_ir` で Generator に渡す直前の IR を文字列で確認可能

## Analyzer

- 各ツリーを単体で解析し、シグネチャ（キーの型と書き込みの有無）を生成. SubTree の呼び出しはシグネチャのみで検査
- SubTree は呼び出し先の展開済みの木を複製し、キーを付け替えて埋め込み. 引数のないキーは呼び出し毎の非公開キー
- 型はポート・`<Variable>`・呼び出し先のシグネチャ・スクリプトの代入から不動点まで推論

## Generator

- IR を行きがけ順にたどり、各ノードに実行時ノードを1つ生成（組み込みは `src/builtin/`、登録種別はそのインスタンス）
- ポートにスロットへのポインタを設定. 条件とスクリプトは型の決まった式の木にコンパイル
- IR は構築後に破棄. `Tree` に残るのは実行時ノードの配列と最大深さのみ

## ポートの宣言

`In<T>` / `Out<T>` は生成時に名前・型・デフォルト値を、builder が用意した受け皿に宣言. `register_node<T>` / `register_condition<T>` は `T` を1回生成してポート一覧を読み、破棄. これにより Analyzer は葉の生成前にポートを検査可能.

そのため、葉のコンストラクタには副作用を持たせず、ポートの組は条件で変えないこと.
