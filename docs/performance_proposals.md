# 性能の計測と改善案（2026-12-07）

> **採用したもの**：A1（固定長の配列・`Node*`・`inline`）、A3（`&&` / `||` の n 項化）、B2（Script の結合）を実装済み。
> 見送り：A2・A4・A5・A6・A7・B1（ユーザー定義の Condition の純粋さを保証しづらい）・B3・B5・B6。B4 は未定。
> 下の「結果」の表は、試作の時点の数値。

kodama 単体のマイクロベンチ（`bench/micro/`）で 32 ケースを計測し、ボトルネックを callgrind で調べた。効果が大きそうな案は作業ツリーで試作し、同じケースで前後を比べた。試作はこのブランチには入れていない（提案のみ）。

## 計測方法

- **命令数（主な指標）**：callgrind で、定常状態まで 10000 tick 回したあとの 20000 tick の区間だけを集計し、1 tick あたりにする（`bench/micro/instructions.sh`）。決定的で、同じバイナリなら何度測っても 1 命令も変わらない。仮想関数の分岐予測ミスやキャッシュミスは表れないので、壁時計で補う
- **壁時計（補助）**：1 試行 ~20 ms を 31 回、中央値を取る。CPU を `taskset` で固定し、現状と試作を交互に 5 ラウンド回して、ラウンドごとの中央値の中央値を使う
- **環境**：クラウド VM（Intel Xeon 2.1GHz・4 vCPU・KVM）、GCC 13.3、Release。同じバイナリでも壁時計は ±20〜40% 揺れたので、細かい差は命令数で判断した
- tick ごとに `if (tree->tick() != Running) tree->initialize();` を回す。根が毎 tick 終わるケース（`leaf` など）は、根に入り直すコストを含む

## ケース

| ケース | 中身 |
| --- | --- |
| `leaf` / `wide*` / `deep*_noopt` | 葉1個、Sequence の下に Noop N 個、Sequence を N 段（最適化なし） |
| `deep_mixed16` | 平坦化できない深さ 16 の経路（各段で失敗する `If` と `Script` をはさむ Fallback / Sequence） |
| `resume_*` | Running の葉の再開 |
| `if_call<N>` / `while_call<N>` | 条件 `IsPositive(x: x)` を N 個 `&&` でつないだ `If` / `While`。`If` は入るときだけ、`While` は毎 tick 評価 |
| `while_expr16` | Condition を呼ばない式（`x > 0 && ...` 16 個）の `While` |
| `while_call16_writes` | `while_call16` の子が毎 tick 別のキーへ書く |
| `while_nested8` | `While(x > 0)` を 8 段入れ子にして Running の葉 |
| `port_*` / `start_succeed` / `halt_alternate` / `timeout_*` / `repeat_noop` | ポートの読み書き、葉の開始と終了、中断、Timeout、Repeat |
| `script8_seq` | Sequence の中に `Script x := x + 1` を 8 個並べてから Noop |
| `fallback_if16` / `fallback_fail8` | 失敗する `If` 16 個 / 失敗する Action 8 個のあとに Noop |
| `parallel*` | Parallel の子が Running / Noop |
| `robot` | `bench/trees/kodama/scenarios/robot.xml`（`bench/src/benchmarks/robot.cpp` と同じ規則でセンサ値を変える） |

## 結果

「A1 のみ」は提案 A1 だけ、「試作すべて」は A1・A2・A3・B1・B2 を入れたもの。命令数は 1 tick あたり、壁時計は ns/tick。

| ケース | 命令数 現状 | A1 のみ | 試作すべて | 差 | 壁時計 現状 | 試作すべて | 差 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `leaf` | 144 | 112 | 125 | -13% | 9.1 | 9.7 | +7% |
| `wide16` | 178 | 139 | 144 | -19% | 15.3 | 10.7 | -30% |
| `wide256` | 173 | 136 | 141 | -19% | 13.8 | 8.5 | -38% |
| `deep16_noopt` | 1808 | 1216 | 1229 | -32% | 199.5 | 139.2 | -30% |
| `deep64_noopt` | 6800 | 4528 | 4541 | -33% | 698.7 | 587.3 | -16% |
| `deep_mixed16` | 3848 | 2696 | 2709 | -30% | 345.9 | 246.5 | -29% |
| `resume_deep64_noopt` | 79 | 76 | 62 | -22% | 6.3 | 6.0 | -4% |
| `resume_leaf` | 79 | 76 | 62 | -22% | 6.2 | 5.5 | -11% |
| `if_call1` | 79 | 76 | 62 | -22% | 7.1 | 5.2 | -27% |
| `while_call1` | 123 | 118 | 133 | +8% | 10.3 | 11.5 | +11% |
| `if_call16` | 79 | 76 | 62 | -22% | 6.7 | 5.4 | -20% |
| `while_call16` | 453 | 448 | 133 | -71% | 50.3 | 10.5 | -79% |
| `if_call64` | 79 | 76 | 62 | -22% | 6.9 | 5.2 | -25% |
| `while_call64` | 1509 | 1504 | 133 | -91% | 215.0 | 11.3 | -95% |
| `while_expr16` | 405 | 400 | 133 | -67% | 49.8 | 11.3 | -77% |
| `while_nested8` | 407 | 374 | 369 | -9% | 40.4 | 44.5 | +10% |
| `port_read_bb` | 145 | 113 | 126 | -13% | 10.6 | 9.6 | -9% |
| `port_read_lit` | 145 | 113 | 126 | -13% | 11.1 | 10.0 | -10% |
| `port_write` | 152 | 120 | 130 | -14% | 12.8 | 11.2 | -13% |
| `start_succeed` | 153 | 121 | 134 | -12% | 14.0 | 11.7 | -17% |
| `halt_alternate` | 190 | 150 | 162 | -15% | 15.4 | 13.4 | -13% |
| `timeout_noop` | 320 | 247 | 260 | -19% | 62.6 | 46.8 | -25% |
| `timeout_running` | 158 | 153 | 162 | +3% | 42.2 | 38.8 | -8% |
| `script8_seq` | 1640 | 1293 | 648 | -60% | 156.0 | 58.9 | -62% |
| `fallback_if16` | 2079 | 1452 | 1465 | -30% | 176.4 | 125.6 | -29% |
| `fallback_fail8` | 182 | 142 | 148 | -19% | 12.3 | 9.9 | -19% |
| `parallel4_running` | 461 | 459 | 389 | -16% | 37.6 | 30.6 | -19% |
| `parallel16_running` | 1589 | 1575 | 1337 | -16% | 135.2 | 88.8 | -34% |
| `parallel4_noop` | 875 | 706 | 771 | -12% | 68.7 | 53.5 | -22% |
| `repeat_noop` | 173 | 136 | 141 | -18% | 10.5 | 8.7 | -17% |
| `robot` | 716 | 704 | 275 | -62% | 89.5 | 32.2 | -64% |
| `while_call16_writes` | 560 | 560 | 218 | -61% | 57.3 | 11.2 | -80% |

- 試作の差分でも、kodama の既存テスト（11 個、参照実装との突き合わせのファズを含む）はすべて通る
- 条件を毎 tick 評価する木（`robot`・`while_*`）で 60〜95%、木をたどる木で 20〜30%、Script の多い木で 60% 減る
- 悪化したのは `while_call1`（+8%）と `while_nested8` の壁時計。A2（再開の fast path）で検査の経路が関数1段ぶん遠くなったのと、B1 で Condition 1 個だけの式にもキャッシュを付けたため。どちらも下の注意のとおり調整できる

## ボトルネック

callgrind で見た、現状の主な内訳。

| 経路 | 内訳 |
| --- | --- |
| 木をたどる（`deep_mixed16`） | `Strand::push` がインライン化されず、呼び出しになっている（1回 ~20 命令、全体の 26%）。`std::vector::push_back` の再確保の経路が大きいため。`Strand::tick` 自体も添字 → `nodes_` → ポインタの間接参照が多い |
| 条件の評価（`robot`） | `a && b && ...` が右に深い `LogicalAnd` の木で、1項ごとに `LogicalAnd::evaluate` → `ConditionCall::evaluate` → `IsPositive::evaluate` と仮想呼び出しが 3 段。`robot` の 70% が条件の評価 |
| 再開（`resume_leaf`） | 79 命令のうち `Strand::tick` が 45。根に入る・検査する・子を積むのループを1つの関数に持つので、再開するだけでも入口が重い |
| Script（`script8_seq`） | Script 1つごとにノードの積み下ろしと、`Set` → `Arithmetic` → `Read` / `Constant` の仮想呼び出し |
| Parallel（`parallel4_running`） | 子1つあたり ~95 命令。子ごとに `Strand::tick` を丸ごと通る |
| 時刻 | `steady_clock::now()` がこの VM で 1 回 34 ns。Running の葉の再開（~6 ns）の 6 倍で、`Timeout` があると毎 tick 払う |

## 提案

### A. 実行時の挙動

#### A1. Strand の push / pop をインラインにし、固定長の配列と `Node*` で持つ【試作・効果大】

3つの変更からなる。HEAD から、どれを入れるかをマクロで切り替えられる Strand を作り、組み合わせごとに測った（どれもテストは通る）。

| 変更 | 中身 |
| --- | --- |
| インライン化 | `push` / `pop` をインラインにする。今は `std::vector::push_back` の再確保の経路があるせいで GCC がインライン化せず、呼び出しになっている |
| 固定長の配列 | `path_` / `checkpoints_` を `std::vector` から容量 `max_depth` の配列と長さにする。容量は構築時に決まっているので、`push_back` の容量確認がいらない |
| `Node*` | `path_` に添字ではなく `Node*` を積む。`tree_.nodes_[path_[i]]` の間接参照が1段減る。`running_path()` 用に `Node` に添字（`index_`）を持たせ、`running_path()` は値で返す（`Node` の大きさは padding に収まり変わらない） |

命令数（1 tick あたり）。v0 は HEAD と同じ形（`push` / `pop` をインライン化しない）。

| ケース | HEAD | v0 そのまま | v1 インライン化 | v2 + 固定長の配列 | v3 + `Node*` | v4 + 両方 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `deep_mixed16` | 3848 | 3749 | 2891 | 2856 | 2795 | 2760 |
| `fallback_if16` | 2079 | 2025 | 1557 | 1537 | 1506 | 1486 |
| `deep64_noopt` | 6800 | 6605 | 4915 | 4848 | 4723 | 4656 |
| `leaf` | 144 | 141 | 115 | 112 | 115 | 112 |
| `resume_leaf` | 79 | 79 | 79 | 77 | 76 | 74 |
| `while_nested8` | 407 | 407 | 407 | 382 | 355 | 355 |
| `parallel4_noop` | 875 | 860 | 762 | 706 | 762 | 746 |
| `robot` | 716 | 716 | 713 | 706 | 697 | 697 |

（v2・v3・v4 はどれもインライン化込み。固定長の配列と `Node*` だけでインライン化しない版は `deep_mixed16` で 3156 命令）

壁時計（ns/tick、5つを交互に 7 ラウンド回した中央値）

| ケース | v0 | v1 | v2 | v3 | v4 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `deep_mixed16` | 299 | 246 | 224 | 234 | 240 |
| `fallback_if16` | 174 | 107 | 105 | 101 | 109 |
| `leaf` | 7.6 | 6.3 | 6.4 | 6.5 | 6.8 |
| `resume_leaf` | 6.3 | 6.3 | 5.7 | 5.0 | 5.5 |

- 効果のほとんどは**インライン化**（v0 → v1）。木をたどるケースで命令数 -18〜26%、壁時計 -18〜39%。cpp の定義に `inline` を付けるだけでよい（何も付けないと GCC はインライン化しない。下の表）
- **固定長の配列**（v1 → v2）は命令数 -1〜2%（`parallel4_noop` は -7%、`while_nested8` は -6%）。壁時計では揺れに埋もれる
- **`Node*`**（v1 → v3）は、Strand が `nodes_` を引き直す回数が多い経路で効く。命令数は、木をたどるケースで -3%、検査（`while_nested8`）で -13%、再開で -4%。壁時計は再開の `resume_leaf` だけ差が見える
- 優先はインライン化。固定長の配列と `Node*` は小さく効くが、`Node*` は `running_path()` の戻り値が参照から値になる

インライン化しない場合と、コードの大きさ（GCC 13.3、`-O3`）

| 組み合わせ | `tick` 内の `push` / `pop` の呼び出し | `Strand::tick` の大きさ | `deep_mixed16` | `fallback_if16` | `while_nested8` |
| --- | ---: | ---: | ---: | ---: | ---: |
| vector・添字（HEAD と同じ） | 2 | 397 B | 3749 | 2025 | 407 |
| 固定長の配列・添字 | 2 | 379 B | 3252 | 1753 | 382 |
| vector・`Node*` | 2 | 351 B | 3654 | 1975 | 355 |
| 固定長の配列・`Node*` | 2 | 339 B | 3156 | 1702 | 355 |
| vector・添字 + `inline` | 0 | 1182 B | 2891 | 1557 | 407 |
| 固定長の配列・`Node*` + `inline` | 0 | 403 B | 2760 | 1486 | 355 |

- 何も付けないと、固定長の配列にしても GCC は `push` / `pop` をインライン化しない（外部リンケージのメンバ関数のため）。cpp の定義に `inline` を付けるだけでインライン化される。`always_inline` までは要らない
- インライン化しなくても、固定長の配列だけで木をたどるケースは命令数 -13%（`push` の中の容量確認と再確保の分岐が消える）。`Node*` だけでは -3%（検査の `while_nested8` は -13%）
- vector のままインライン化すると、再確保の経路ごと展開されて `tick` が 3 倍（1182 B）になる。固定長の配列なら 403 B で、インライン化しない場合とほぼ同じ大きさ。インライン化するなら固定長の配列と組み合わせる

#### A2. 再開だけの tick に fast path を作る【試作・トレードオフあり】

- `Strand::tick` の入口で「検査するノードがなく、根も積まない」を判定し、先端の `tick()` だけを呼んで Running なら返す。積み下ろしのループと検査は別の関数にする
- 効果：Running の葉の再開が 79 → 62 命令（-22%）。長く続く Action を再開する tick は実機でいちばん多い
- 注意：別関数にしたぶん、検査（`While`・`Timeout`）と根に入る経路が ~10 命令増える。`checkpoint_count_ != 0` の場合も fast path で検査してから先端を再開するようにすれば、`While` の下の再開も速くできる（未試作）

#### A3. `&&` / `||` を n 項のノードにする【試作】

- コンパイル時に同じ演算子の入れ子を1列に並べ、`AllOf` / `AnyOf`（子の配列をループで短絡評価）にする。左から評価する順序と短絡は変わらない
- 効果：A1 に足して `while_call16` 448 → 394、`while_call64` 1504 → 1210、`robot` 704 → 554 命令

#### A4. Condition の呼び出しの仮想呼び出しを1段減らす【未試作】

- 今は `ConditionCall::evaluate`（仮想）→ `Condition::evaluate`（仮想）の 2 段。`AllOf` の項に `Condition*` を直接持てる形（項ごとに「式」か「Condition」かのタグを持つ、または `Condition` と `BooleanExpression` が共通の基底を持つ）にすると 1 段になる
- 層の向き（script は component を知らない）を保つには、`evaluate()` だけを持つインターフェースを下の層に置く必要がある
- 見積もり：Condition 1 呼び出しあたり ~5 命令と間接分岐 1 回。B1 を入れるとキャッシュの外れたときだけ効く

#### A5. 時刻を tick に渡せるようにする【未試作】

- `Tree::tick(Clock::time_point now)` を足し、`Context` の時刻をその値で埋める。制御ループは周期の時刻を持っているので、時計を読み直さずに済む
- 効果：`Timeout`・`Delay`・`Sleep` がある木で 1 tick あたり時計 1 回ぶん（この VM で 34 ns、実機でも 15〜25 ns 程度）。`timeout_running` は 42 ns → 10 ns 前後になる見込み

#### A6. Parallel の子が葉1つなら Strand を通さない【未試作】

- 子が Action 1つ（積み下ろしのない葉）なら、子ごとの `Strand::tick` を通さず、Parallel が直接 `tick()` / `halt()` する。どの子が葉かは構築時に分かる
- 見積もり：子1つあたり ~95 → ~30 命令。`parallel16_running` で半分程度

#### A7. 細かいもの【未試作】

- `Control::children_` は `std::vector` でノードの領域（`node_memory_`）の外にある。前順の配列から計算するか、子の添字をノードの領域に置くと、Sequence / Fallback の `next()` の間接参照が減る
- `Action::tick`（`final`）→ `on_tick`（仮想）の 2 段は残る。ユーザーの API を変えずに減らすのは難しい

### B. 構築時の最適化

#### B1. 純粋な条件式の結果を、入力スロットの version で使い回す【試作・効果最大】

- `While` の条件は毎 tick 評価されるが、入力が変わらなければ結果も変わらない。構築時に式が読むスロット（変数と、Condition の `In<T>` が結びついたスロット）を集めて重複を除き、式を `Cached` で包む
- 評価時は2段で確かめる
  1. Blackboard 全体の書き込み回数（`epoch`）が前回と同じなら、そのまま前回の値を返す（比較1回）
  2. 違えば、依存するスロットの `version` を比べ、どれも同じなら前回の値を返す
  3. どれかが変わっていれば評価し直す
- `SlotBase` に持ち主の Blackboard の書き込み回数へのポインタを持たせ、`bump()` で一緒に増やす（`bump()` は hpp でインラインにする）
- Condition は**オプトイン**にする。`T::pure` が真の Condition（結果がポートの入力だけで決まる）だけを対象にし、印のない Condition を1つでも含む式は包まない。Condition の呼び出しのない式（`x > 0 && ...`）はいつも対象にする
- 効果：`robot` 716 → 275 命令（-62%、壁時計 -64%）、`while_call64` -91%。Action が毎 tick 書いても、書くキーが条件と別なら 2. で済み、`while_call16_writes` は -61%
- 注意
  - `Out<T>::reference()` で書いて `touch()` を忘れると古い値を返す（今もドキュメントでは必須だが、守られないと結果が変わるようになる）。`Blackboard::slot<T>()` のポインタから直接書く場合も同じ
  - 比較1つのような安い式は、確かめる方が高い。試作では「Condition を呼ばず演算が 3 未満」は包まないようにした。`while_call1` が +8% なので、Condition 1 個だけの式も外す方がよい
  - Condition の呼び出し回数が変わる（optimization.md の「変わるもの」にすでにある範囲）。参照実装のファズに pure の Condition を足して確かめる必要がある

#### B2. Sequence の中で隣り合う Script を1つにまとめる【試作】

- `Sequence(Script a, Script b, X)` → `Sequence(Script a; b, X)`。Script は同じ tick のうちに続けて実行され、Action の枠を使わず、いつも Success を返し、間で検査も halt も起きないので結果は変わらない。`Fallback` では最初の Script で止まるのでまとめない
- 効果：`script8_seq` 1293 → 635 命令（A1 の上で -51%）。SubTree の展開で Script が並ぶ木で効く

#### B3. 入れ子の While を1つの見張りにまとめる【未試作】

- `While(a, While(b, X))` のように、間に他のノードのない `While` の並びを、条件と else の組を順に持つ1つのノード（見張りのリスト）にする。check のたびの `Strand` のループと仮想呼び出しが、見張りの数ぶんから1回になる
- 内側の `While` が終わったときの外側の `next()`（`loop_count`・Failure の扱い）を同じにする必要があるので、`loop_count` が 1 の組だけを対象にするのが安全。`robot` の2段の `While` がこの形
- 見積もり：見張り1つあたり ~37 命令（`while_nested8`：8段で 407 命令）。8段なら ~150 命令

#### B4. Script の代入をスロットへの直接の更新にする【未試作】

- `x := x + 1` のような「同じ変数 演算 定数」を、`Update` の中に定数を持つノード1つにする（比較の「変数 比較 定数」と同じ考え方）。`Set` → `Arithmetic` → `Read` / `Constant` の仮想呼び出し 4 回が 1 回になる
- 見積もり：`script8_seq` で代入1つあたり ~25 命令減

#### B5. 同じ Condition の呼び出しを共有する【未試作】

- B1 と組み合わせる。pure の Condition で、型と結びつくスロット（リテラルは値）が同じ呼び出しを1つのインスタンスにまとめ、キャッシュも共有する。`IsBatteryLow(battery: battery, threshold: 0.3)` をいくつもの `While` で書く木で、評価が1回になる

#### B6. tick 数を減らす余地

- 「1 tick に Action は1つ」の約束（[design.md](design.md)）があるので、Action をまたいで tick 数を減らすことはできない。Action の枠を使わないもの（定数・Script）はすでに枠を使わない
- 残る候補は `Sleep` / `Wait` のリテラルの `milliseconds <= 0` を `Success` の定数にするくらいで（`Delay(<=0)` と同じ考え方。Action の枠を使わなくなるので1 tick 減る）、効果は小さい

## 優先順位

| 順 | 提案 | 効果 | 変更の大きさ・リスク |
| --- | --- | --- | --- |
| 1 | B1 条件の結果のキャッシュ | 条件の多い木で 60〜90% | 中。pure の API を足す。書き込みの約束を守らないと結果が変わる |
| 2 | A1 Strand の push / pop のインライン化（＋固定長配列・`Node*`） | 木をたどる木で 20〜33%（ほとんどはインライン化） | 小。インライン化だけなら API は変わらない。`Node*` は `running_path()` が値返しになる |
| 3 | B2 Script の結合 | Script の多い木で ~50% | 小。最適化パス1つ |
| 4 | A3 / A4 条件の n 項化と仮想呼び出しの削減 | B1 が外れたときの条件の評価で 15〜25% | 小〜中 |
| 5 | A5 時刻を tick に渡す | Timeout などがある木で 1 tick あたり 15〜35 ns | 小。API を足すだけ |
| 6 | A2 / A6 / B3 / B4 | 再開・Parallel・入れ子の While・Script で 10〜50% | 中。A2 は検査の経路とのトレードオフを詰める |

## 再現

```bash
cmake -S bench/micro -B build-micro && cmake --build build-micro
./build-micro/bench_micro                              # 壁時計（CSV）
bench/micro/instructions.sh ./build-micro/bench_micro  # 命令数（valgrind が必要）

# 別の作業ツリーの kodama と比べる
cmake -S bench/micro -B build-micro-other -DKODAMA_DIR=/path/to/other/kodama
```
