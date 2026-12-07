# マイクロベンチ（kodama 単体）

BT.CPP なしで動く、kodama だけの 1 tick のベンチ。ケースの一覧・計測方法・結果は [`docs/performance_proposals.md`](../../docs/performance_proposals.md)。

```bash
cmake -S bench/micro -B build-micro && cmake --build build-micro
./build-micro/bench_micro                              # 壁時計: 31 試行の中央値・最小・四分位（CSV）
./build-micro/bench_micro robot                        # 1ケースだけ
bench/micro/instructions.sh ./build-micro/bench_micro  # callgrind で 1 tick あたりの命令数（決定的）
```

- 壁時計は VM だと ±20〜40% 揺れる。前後を比べるときは命令数を主に使い、壁時計は `taskset -c <cpu>` で固定して交互に何度か回す
- `-DKODAMA_DIR=<別の kodama/>` で、別の作業ツリーの kodama を同じケースで測れる
