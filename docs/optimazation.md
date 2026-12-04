# 最適化

## 概要

BehaviorTree では xml ファイルを素直にノードのインスタンスに変換し木構造を構築していた。
Konoha では xml ファイルから木構造を構築する際に最適化パスを通し、実行時のパフォーマンス向上を図る。

## 最適化一覧

### BlackBoard の静的型推論

BlackBoard で使用する変数の型を初期化時に推論する。
推論と型検査は省略できない意味解析なので Analyzer で行い、その結果を Generator が使う（[build_pipeline.md](build_pipeline.md)）。

#### 効果

- BlackBoard から変数を取得する際の型チェックやキャストの省略
- 型エラーの検出

### BlackBoard の変数アクセスの最適化

ノードから BlackBoard の変数にアクセスする際に、直接参照を事前に渡しておく。

#### 効果

- BlackBoard から変数を取得する際の検索コストの削減
