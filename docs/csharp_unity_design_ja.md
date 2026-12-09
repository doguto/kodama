# C# / Unity 版の設計（草案）

日本語のみ. 確定したら英語版を作成.

kodama の C# 移植と Unity 向けパッケージの設計. C++ 版の設計（[design_ja.md](design_ja.md)）を前提に、C# と Unity で変わる部分のみを記載.

## 目的と前提

- C++ 版と同じ定義ファイル（XML）・同じ意味論の Behavior Tree を C# で提供. 同じ XML が C++ と C# で同じイベント列を出すことを、共通のテストで保証
- 主な対象は Unity. コア部分は Unity に非依存とし、.NET（ゲームサーバーなど）でも使用可能に
- 1 tick 中のヒープ確保ゼロ（GC Alloc 0 B/tick）. Mono・IL2CPP の両方で
- 比較の相手はデータ駆動の BT（Unity Behavior・NodeCanvas・Behavior Designer・NPBehave など）. 手書きのコードで組む方式（Active Logic など）は、性能の下限の参考値として計測

### 対応環境

| 項目 | 値 | 理由 |
| --- | --- | --- |
| Unity | 6000.0 LTS 以上 | 公式に Roslyn 4.3 の Source Generator（`IIncrementalGenerator`）が使える最初の LTS |
| 言語 | C# 9 | Unity 6.x の上限（CoreCLR の Player も当面 C# 9） |
| コアの API | .NET Standard 2.1 | Unity 6.x の上限 |
| Source Generator | `netstandard2.0`・`Microsoft.CodeAnalysis.CSharp` 4.3 | Unity の要件 |
| スクリプトバックエンド | Mono・IL2CPP | IL2CPP はコード生成の設定 Faster runtime を基準に計測 |

## 全体像

```mermaid
flowchart LR
  subgraph editor["Unity Editor"]
    xml["*.kodama.xml"] --> importer["KodamaImporter<br/>（ScriptedImporter）"]
    importer -- "検査エラー" --> console[Console]
    importer --> asset[("KodamaTreeAsset")]
    check["ビルド前検査<br/>IPreprocessBuildWithReport"] --> asset
  end
  subgraph compile["C# コンパイル"]
    code["ユーザーのノード<br/>[KodamaNode] partial class"] --> gen["Kodama.SourceGenerator"]
    gen --> generated["ポート宣言・登録コード"]
  end
  subgraph player["実行時（Player）"]
    asset --> builder["TreeBuilder.Build"]
    generated --> builder
    builder --> tree["Tree"]
    runner["KodamaRunner / KodamaTickGroup"] -- "Tick()" --> tree
  end
```

C++ 版と同じく、構築（`TreeBuilder.Build`）と実行（`Tree.Tick`）を分離. tick 中に名前の検索・型検査・ヒープ確保・エラーは発生しない.

## パッケージ構成

| アセンブリ | 依存 | 内容 |
| --- | --- | --- |
| `Kodama`（コア） | なし（.NET Standard 2.1） | core・blackboard・component・runtime・script・builtin・builder. C++ の `libkodama` に相当 |
| `Kodama.Unity` | `Kodama`・UnityEngine | `KodamaTreeAsset`・`KodamaRunner`・`KodamaTickGroup`・Unity の時計 |
| `Kodama.Unity.Editor` | `Kodama.Unity`・UnityEditor | Importer・ビルド前検査・Inspector・（後で）デバッガー |
| `Kodama.SourceGenerator` | Roslyn 4.3 | ポート宣言と登録コードの生成、ノード定義の診断 |

- コアは UnityEngine を参照しない. `dotnet test` で Unity なしにテストでき、NuGet でも配布可能
- コアはソースのまま UPM パッケージに入れる（DLL にしない）. IL2CPP の最適化とデバッグのため
- Source Generator は DLL をパッケージに同梱し、`.meta` に `RoslynAnalyzer` ラベルと全プラットフォーム除外を設定

### リポジトリ

C# 版は別リポジトリ `kodama-cs`. この文書も `kodama-cs` の作成時に移す.

```
kodama-cs/
  Kodama.sln
  src/Kodama.SourceGenerator/
  test/Kodama.Tests/                 # コアのテスト（dotnet test）
  bench/Kodama.Bench/                # BenchmarkDotNet
  Packages/com.doguto.kodama/        # UPM パッケージ. コアのソースの正本
    Runtime/Core/                    # Kodama（コア）
    Runtime/Unity/                   # Kodama.Unity
    Editor/                          # Kodama.Unity.Editor
    Analyzers/Kodama.SourceGenerator.dll
  Sandbox/                           # 結合テスト・IL2CPP ビルド・ベンチ用の Unity プロジェクト
  conformance/                       # kodama の conformance/ を submodule で参照
```

- csproj は `Packages/com.doguto.kodama/Runtime/Core/**/*.cs` をリンクしてビルド. ソースの正本は1か所
- UPM の git URL は `?path=Packages/com.doguto.kodama` で指定

### C++ 版との同期

リポジトリが分かれるため、意味論の一致は適合テストで保証.

- 適合テスト（XML + 期待するイベント列）の正本は `kodama` の `conformance/`. C++ 版の変更と同じ PR で更新
- `kodama-cs` は `kodama` を git submodule として参照し、固定したコミットの `conformance/` を実行. 追従は submodule の更新の PR で行い、差分がそのまま C# 側の移植作業の一覧になる
- 定義ファイルの仕様（要素・属性・スクリプト）の変更は C++ 版が先行. C# 版の対応状況は `kodama-cs` の README に、対応する `kodama` のバージョンとして記載

## C++ からの対応表

| C++ | C# | 備考 |
| --- | --- | --- |
| `Status` | `enum Status : byte` | |
| `Node`（仮想関数 `tick`・`next`・`halt`） | `abstract class Node` | 組み込みノードは `sealed` |
| `NodeResult` | `readonly struct NodeResult` | |
| `Strand` | `int[]` の stack | 容量は最大深さで固定 |
| ノードを単一領域に前順で配置 | `Node[]` に前順で格納 | C# ではオブジェクトの配置を制御できない. 構築時に前順で生成し、ヒープ上でも近くに並ぶことを期待 |
| `Slot<T>` へのポインタ | `sealed class Slot<T> { public T Value; public uint Version; }` への参照 | 読み込みは参照を1回たどるのみ. ボックス化なし |
| `In<T>` / `Out<T>` | `In<T>` / `Out<T>`（`sealed class`） | `Value` プロパティ・`Set()` |
| `Parse<T>` の特殊化 | `IParser<T>` を `TreeBuilder.RegisterParser` で登録 | |
| `Context::now()`（`time_point`） | `Context.Now`（`double` 秒） | Unity の時間に合わせて秒. tick 中は値を固定 |
| `Tree::post` / `Inbox`（lock-free） | `Tree.Post<T>` / `Inbox` | Unity でもジョブ・通信スレッドからの書き込みに使う |
| `Tree::sleep` / `wake` | コアに残し、Unity 層では使わない | Unity は `Update` から `Tick` する |
| `kodama::Error`（`file:line:column`） | `KodamaException`（`Location` 付き） | |
| `kodama_check_trees`（CMake） | Importer とビルド前検査 | 後述 |

### ポートの宣言

C# のフィールド初期化子では `this` を参照できず、C++ の `In<double> speed{this, "speed", 0.5};` の書き方は不可. そのため、属性を付けたフィールドから Source Generator が宣言のコードを生成する方式を採用.

```csharp
[KodamaNode("Approach")]
public sealed partial class Approach : Action
{
    [Port(Default = 0.5)] In<double> speed;
    [Port] In<string> target;
    [Port] Out<bool> arrived;

    protected override void OnStart() { ... }
    protected override Status OnTick() => ...;
}
```

生成されるコード:

```csharp
partial class Approach
{
    protected override void DeclarePorts(PortDeclarer ports)
    {
        speed = ports.In<double>("speed", 0.5);
        target = ports.In<string>("target");
        arrived = ports.Out<bool>("arrived");
    }
}
```

- ポート名の既定はフィールド名. `[Port("name")]` で変更
- 既定値は属性に書ける定数のみ. それ以外は文字列で書き、`IParser<T>` で変換

- `partial` でないクラス、`[Port]` のないポート型のフィールド、`DeclarePorts` の手書きは Source Generator の診断でエラー
- コアが知るのは生成された `DeclarePorts` のみで、Source Generator には非依存. コアの単体テストではテスト用のノードに `DeclarePorts` を直接書く（利用者向けには公開しない書き方）

C++ と同じく、`DeclarePorts` は登録時に1回呼んでポート一覧を読み取る. 副作用を持たせないこと.

### 登録

```csharp
var builder = new TreeBuilder();
builder.RegisterNode("Approach", () => new Approach());
builder.RegisterCondition("IsBatteryLow", () => new IsBatteryLow());
builder.RegisterNode("Grasp", () => new Grasp(arm));   // 共有するものはクロージャで

// Source Generator が [KodamaNode] から生成
KodamaRegistry.RegisterAll(builder);
```

- 生成はファクトリーのデリゲート. リフレクション（`Activator`・`MakeGenericType`）は使わない
- 引数が必要なノードは `[KodamaNode]` を付けずに手で登録

## Source Generator の範囲

| する | しない |
| --- | --- |
| `[Port]` フィールドから `DeclarePorts` を生成 | XML の読み込み |
| `[KodamaNode]` から `KodamaRegistry.RegisterAll` を生成 | ツリーのコード生成（当面） |
| 診断: `partial` でない・基底クラスが違う・`Out` に既定値・同じノード名の重複 | |

### XML を Source Generator で読まない理由

- Unity では XML を `<名前>.<アナライザー名>.additionalfile` という名前にしないと Source Generator に届かない
- 「複数ファイルのうち1つしか届かない」「Packages 内のファイルが届かない」という報告があり、不安定
- XML の検査は Importer 側で完全にできる（後述）. 実行時にノードの型が分かっているので、Source Generator 経由より検査範囲も広い

### ツリーのコード生成をしない理由

C++ 版では、ツリーを C++ コードに変換する事前ビルドは tick 性能に差がなく不採用（[design_ja.md](design_ja.md)）. C# でも、Running 中の再開は strand の先端からで、差が出るのは仮想呼び出しの分のみと予想. フェーズ 2 で計測し、手書き方式との差が大きい場合のみ再検討.

## Unity 連携

### 定義ファイルと Importer

- 拡張子は `.kodama.xml`. `.xml` は Unity 標準の TextAsset で上書きできないため、複合拡張子で専用の `ScriptedImporter` を既定にする
- 読み込み結果は `KodamaTreeAsset`（ScriptableObject）. 中身は元のテキストとファイル名
- 読み込み時に Analyzer まで実行して検査. エラーは `ctx.LogImportError` で、`file:line:column` 付きで Console に出力
- 登録済みノードのポートは、Editor で `KodamaRegistry`（生成コード）から取得. C++ の `kodama_check_trees` と違い、登録したノードのポートも検査できる
- ノードの C# を変更したら定義ファイルを検査し直す必要がある. コンパイル後にポート一覧のハッシュを `AssetDatabase.RegisterCustomDependency` で更新し、Importer は `ctx.DependsOnCustomDependency` で依存させる

### ツリーの集まり

C++ の `build` は渡したファイルを1つの集まりとして扱う. Unity では:

- 検査: プロジェクト内の全 `.kodama.xml` を1つの集まりとし、ツリーの `id` はプロジェクト全体で一意
- 実行時: `TreeBuilder.Build(IReadOnlyList<KodamaTreeAsset>, "Main")`. `KodamaRunner` には入口のアセットを指定し、SubTree で参照するアセットは Importer が依存として記録して自動で集める

### ビルド前検査

`IPreprocessBuildWithReport` で全 `KodamaTreeAsset` を検査し、エラーがあれば Player のビルドを失敗させる.

### 実行

```csharp
public sealed class KodamaRunner : MonoBehaviour
{
    [SerializeField] KodamaTreeAsset entry;
    [SerializeField] string treeId = "Main";
    [SerializeField] KodamaTickGroup group;   // 未指定なら自分の Update で tick
}
```

- エージェントが多い場合は `KodamaTickGroup` に登録し、1つの `Update` から全ツリーを tick. MonoBehaviour ごとの `Update` 呼び出しのコストを避けるため
- `KodamaTickGroup` は将来、1フレームに tick するツリー数の上限（時間分割）を持てるように
- 時計の既定は `Time.timeAsDouble`（timeScale の影響あり）. `Time.unscaledTimeAsDouble` と自前の時計も選択可
- 1 tick に Action は1つ、の規則は C++ と同じ. Unity では「Action の切り替えは1フレームに1回」

### ホットリロード

Play 中に `.kodama.xml` を読み直したら、`KodamaRunner` が同じ Blackboard で `Tree` を作り直して差し替える. Editor のみ、既定で有効. C++ 版が自動の差し替えをしないのは実機で危険なためで、Editor では開発の便宜を優先.

## IL2CPP 対応

| 制約 | 対応 |
| --- | --- |
| リフレクションで生成した型・メソッドはストリッピングで消える | ノードの生成はファクトリーのデリゲート、ポートの宣言は生成コード. `link.xml` 不要を目標に |
| `MakeGenericType` などで実行時に作るジェネリック型は AOT で用意されない | `Slot<T>` の生成は、ポート（`In<T>`）自身のジェネリックなメソッドに任せる. `<Variable>` の型は `long`・`double`・`bool`・`string` に固定 |
| ジェネリックな virtual メソッドの呼び出しは共有コード（Full Generic Sharing）で遅い | ジェネリックな virtual メソッドを作らない. ジェネリックはクラス側に |
| JIT がない. `System.Linq.Expressions` の `Compile` はインタプリタになり遅い | スクリプトは型の決まった式の木（`sealed` な `BoolExpression` などの派生クラス）にコンパイル. C++ と同じ方式 |
| null チェック・配列の境界チェックが生成される | 毎 tick の経路（`Strand`・組み込みノード）に `Il2CppSetOption` で無効化を指定. 属性はコアに `internal` で定義（Unity が名前で認識するかはフェーズ 0 で確認） |
| `System.Xml` はビルドサイズとストリッピングの面で重い | 使わない. XML パーサは C++ 版と同じく自前で移植 |

## GC ゼロの方針

- tick 中: ノード・strand・Slot は構築時に確保済み. ボックス化・クロージャ・`foreach`（構造体でない列挙子）・LINQ・文字列結合を使わない
- `Post<T>` は送信ごとに確保1回（C++ と同じ）. 確保しない方式は後で検討
- 検査: .NET のテストでは `GC.GetAllocatedBytesForCurrentThread()` の差分が 0 であること. Unity では Performance Testing パッケージで GC Alloc を計測（Mono・IL2CPP）

## テスト

| 種類 | 実行場所 | 内容 |
| --- | --- | --- |
| コアの単体テスト | `dotnet test`（Linux CI） | C++ の `test/` を移植 |
| 適合テスト | C++（ctest）と C#（dotnet test）の両方 | `conformance/` の XML と期待するイベント列. C++ と C# の意味論の一致を保証 |
| ファジング | `dotnet test` | C++ の `test_reference_fuzz` と同じく、最適化なし・ありでイベント列が一致すること |
| Unity の結合テスト | Unity Test Framework（Edit Mode・Play Mode） | Importer・Runner・ホットリロード |
| IL2CPP | Sandbox の Player ビルド | ストリッピング「High」で全組み込みノードと生成コードが動くこと |

Unity の CI は GameCI を想定. Unity のライセンスを GitHub の Secret に登録する必要がある.

## ベンチマーク

- .NET: BenchmarkDotNet. 傾向の確認用で、Unity の性能の代わりにはしない
- Unity: Sandbox の Player ビルド（Mono と IL2CPP）で Performance Testing パッケージを使用. 指標は tick 時間（p50・p99）・GC Alloc・N エージェント（100・1,000・10,000）での1フレームの時間
- シナリオは C++ の `bench/` と同じ（配達ロボットのツリー、条件30個など）
- 比較の対象: Unity Behavior・NPBehave・Fluid Behavior Tree・手書き方式（Active Logic 相当、下限の参考値）. 有料のアセットはライセンスを確認してから

## フェーズ

| フェーズ | 内容 | 完了の条件 |
| --- | --- | --- |
| 0. 検証 | `kodama-cs` を作成し、Unity 6000.0 で最小構成を試作: パッケージ内の Source Generator が利用者の asmdef に効くか、`.kodama.xml` の Importer が既定になるか、`RegisterCustomDependency` で再インポートされるか、IL2CPP（ストリッピング High）で動くか、`Il2CppSetOption` が効くか | 各項目の結果を記録. Source Generator が効かない場合は、宣言の方式から設計を見直す |
| 1. コア | Blackboard・ポート（`DeclarePorts` を直接書く）・Strand・組み込みノード・スクリプト・XML パーサ・Analyzer・Generator. Optimizer は除く | 適合テストが C++ と一致 |
| 2. 最適化と計測 | Optimizer の移植. .NET と Unity（IL2CPP）でのベンチ. GC ゼロの確認 | 計測結果を `bench/` に記録. ツリーのコード生成の要否を判断 |
| 3. Unity 連携 | Source Generator・Importer・ビルド前検査・Runner・TickGroup・ホットリロード | Sandbox で Play Mode・IL2CPP のテストが通る |
| 4. 可視化 | 実行中のツリーを表示する読み取り専用のグラフ（Graph Toolkit か UI Toolkit） | Running・Success・Failure を色で表示 |
| 5. 発展 | 測定次第: ツリーのコード生成、Burst・DOTS 版、GUI での編集（保存先は XML のまま） | |

可視化（フェーズ 4）では、最適化で変わったノードと XML の位置の対応が必要. 構築時に各実行時ノードへ元の位置を保持させる（デバッグ時のみ）.

## 未決事項

- 最低の Unity バージョン（6000.0 LTS で良いか）
- パッケージ名・名前空間（`com.doguto.kodama`・`Kodama` を仮置き）
- `Action` という名前が `System.Action` と衝突する. `using` で問題になるため、C# 版のみ `ActionNode` などに変えるか
- 時間の単位を `double` 秒にするか、`long`（ナノ秒など）にするか
- ツリーの集まりの単位（プロジェクト全体で `id` を一意にする案で良いか）
- 配布経路（git URL・OpenUPM・Asset Store）
