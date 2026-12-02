#!/usr/bin/env bash
# kodama-bench を用意して動かす。
#   ./benchmarker/scripts/run.sh [scenario.yaml]
# 環境変数:
#   BTCPP_PREFIX  BT.CPP のインストール先（未指定なら ROS 2 → benchmarker/.deps/btcpp の順に探し、無ければソースからビルド）
#   BTCPP_TAG     ソースからビルドするときのタグ（既定 4.6.2）
#   SKIP_APT=1    apt を使わない
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BENCH="$ROOT/benchmarker"
BUILD="$BENCH/build"
SCENARIO="${1:-$BENCH/examples/pick_and_place.yaml}"
BTCPP_TAG="${BTCPP_TAG:-4.6.2}"
WORK="$BENCH/.deps"  # ビルドに使うものは全部ここ（.gitignore 済み）
mkdir -p "$WORK"

say() { printf '\n\033[1m== %s\033[0m\n' "$*"; }

# ---- 環境
say "environment"
uname -srm
if grep -qi microsoft /proc/version 2>/dev/null; then
  if [ -d /run/WSL ] || uname -r | grep -qi wsl2; then
    echo "WSL2"
  else
    echo "WSL1 かもしれない: システムコールの計測が大きくずれるので WSL2 で動かすこと（PowerShell で wsl -l -v）" >&2
  fi
fi
nproc | sed 's/^/cpus: /'
cat /sys/devices/system/clocksource/clocksource0/current_clocksource 2>/dev/null | sed 's/^/clocksource: /' || true

# ---- 依存
if [ "${SKIP_APT:-0}" != 1 ] && command -v apt-get >/dev/null; then
  need=()
  for p in g++ cmake ninja-build git libyaml-cpp-dev; do
    dpkg -s "$p" >/dev/null 2>&1 || need+=("$p")
  done
  if [ ${#need[@]} -gt 0 ]; then
    say "apt install ${need[*]}"
    sudo apt-get update -q
    sudo apt-get install -y -q "${need[@]}"
  fi
fi

# ---- tickOnce の待ち（条件変数の 0ms 待ち）のコスト
say "condition_variable::wait_for(0)  (BT.CPP の tickOnce が Running のたびに呼ぶ)"
cat > "$WORK/cv.cpp" <<'EOF'
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
int main() {
  std::mutex m; std::condition_variable cv; bool ready = false;
  for (int r = 0; r < 3; r++) {
    auto t = std::chrono::steady_clock::now();
    const int N = 100000;
    for (int i = 0; i < N; i++) { std::unique_lock lk(m); cv.wait_for(lk, std::chrono::microseconds(0), [&] { return ready; }); }
    std::printf("  run %d: %.2f us\n", r + 1,
      std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count() / N);
  }
}
EOF
g++ -O2 -std=c++20 "$WORK/cv.cpp" -o "$WORK/cv" -lpthread
"$WORK/cv"

# ---- BT.CPP
find_btcpp() {
  for p in "${BTCPP_PREFIX:-}" /opt/ros/jazzy /opt/ros/humble /opt/ros/rolling "$WORK/btcpp"; do
    [ -n "$p" ] && [ -f "$p/share/behaviortree_cpp/cmake/behaviortree_cppConfig.cmake" -o -f "$p/lib/cmake/behaviortree_cpp/behaviortree_cppConfig.cmake" ] && { echo "$p"; return; }
  done
}
BT="$(find_btcpp || true)"
if [ -z "$BT" ]; then
  say "BT.CPP $BTCPP_TAG をソースからビルド（benchmarker/.deps/btcpp）"
  src="$WORK/src/BehaviorTree.CPP"
  [ -d "$src" ] || git clone -q --depth 1 -b "$BTCPP_TAG" https://github.com/BehaviorTree/BehaviorTree.CPP.git "$src"
  cmake -S "$src" -B "$src/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$WORK/btcpp" \
    -DBTCPP_UNIT_TESTS=OFF -DBTCPP_EXAMPLES=OFF -DBTCPP_GROOT_INTERFACE=OFF -DBTCPP_SQLITE_LOGGING=OFF -DBUILD_TESTING=OFF >/dev/null
  cmake --build "$src/build"
  cmake --install "$src/build" >/dev/null
  BT="$WORK/btcpp"
fi
echo "BT.CPP: $BT"

# ---- kodama-bench
say "build kodama-bench"
cmake -S "$BENCH" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$BT" >/dev/null
cmake --build "$BUILD"
export LD_LIBRARY_PATH="$BT/lib:${LD_LIBRARY_PATH:-}"

# ---- 実行
say "run $(basename "$SCENARIO")"
cd "$(dirname "$SCENARIO")"
"$BUILD/kodama-bench" "$(basename "$SCENARIO")" || echo "（しきい値を満たさない項目あり: 終了コード $?）"
