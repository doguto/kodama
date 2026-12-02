#!/usr/bin/env bash
# kodama-bench を用意して動かす。
#   ./benchmarker/scripts/run.sh [シナリオ] [kodama-bench のオプション...]
#   ./benchmarker/scripts/run.sh r2/arena --timeline   # benchmarker/scenarios/r2/arena.yaml
#   ./benchmarker/scripts/run.sh --list                # シナリオの一覧
# シナリオはファイルのパスか、scenarios/ と examples/ の下の名前（.yaml は省略可）
# 環境変数:
#   BTCPP_PREFIX  BT.CPP のインストール先（未指定なら ROS 2 → benchmarker/.deps/btcpp の順に探し、無ければソースからビルド）
#   BTCPP_TAG     ソースからビルドするときのタグ（既定 4.11.1。4.6 系は R2 の式 `!= -99` を読めない）
#   SKIP_APT=1    apt を使わない
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BENCH="$ROOT/benchmarker"
BUILD="$BENCH/build"
list_scenarios() {
  (cd "$BENCH" && find scenarios examples -name '*.yaml' 2>/dev/null | sort | sed -E 's#^(scenarios|examples)/##; s#\.yaml$##; s#^#  #')
}
if [ "${1:-}" = "--list" ]; then
  echo "scenarios:"
  list_scenarios
  exit 0
fi
SCENARIO_ARGUMENT="${1:-pick_and_place}"
[ $# -gt 0 ] && shift
SCENARIO=""
for candidate in "$SCENARIO_ARGUMENT" "$BENCH/scenarios/$SCENARIO_ARGUMENT" "$BENCH/scenarios/$SCENARIO_ARGUMENT.yaml" "$BENCH/examples/$SCENARIO_ARGUMENT" "$BENCH/examples/$SCENARIO_ARGUMENT.yaml"; do
  if [ -f "$candidate" ]; then SCENARIO="$(cd "$(dirname "$candidate")" && pwd)/$(basename "$candidate")"; break; fi
done
if [ -z "$SCENARIO" ]; then
  echo "シナリオ '$SCENARIO_ARGUMENT' が見つからない。一覧:" >&2
  list_scenarios >&2
  exit 2
fi
if grep -q '\${R2_ROOT}' "$SCENARIO" && [ -z "${R2_ROOT:-}" ]; then
  echo "このシナリオは R2_ROOT（R2 のリポジトリの場所）が必要: R2_ROOT=~/path/to/r2 $0 $SCENARIO_ARGUMENT" >&2
  exit 2
fi
BTCPP_TAG="${BTCPP_TAG:-4.11.1}"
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
  for item in g++ cmake ninja-build git libyaml-cpp-dev; do
    dpkg -s "$item" >/dev/null 2>&1 || need+=("$item")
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
#include <sys/prctl.h>
static double run() {
  std::mutex mutex; std::condition_variable condition; bool ready = false;
  auto started_at = std::chrono::steady_clock::now();
  const int iterations = 50000;
  for (int index = 0; index < iterations; index++) { std::unique_lock lock(mutex); condition.wait_for(lock, std::chrono::microseconds(0), [&] { return ready; }); }
  return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - started_at).count() / iterations;
}
int main() {
  // 通常のスレッドは timer slack（既定 50us）の分だけ、時間付きの待ちが遅れて返る
  for (int repetition = 0; repetition < 3; repetition++) std::printf("  timer slack %6d ns: %.2f us\n", prctl(PR_GET_TIMERSLACK), run());
  prctl(PR_SET_TIMERSLACK, 1);
  for (int repetition = 0; repetition < 3; repetition++) std::printf("  timer slack %6d ns: %.2f us\n", prctl(PR_GET_TIMERSLACK), run());
}
EOF
g++ -O2 -std=c++20 "$WORK/cv.cpp" -o "$WORK/cv" -lpthread
"$WORK/cv"

# ---- BT.CPP
find_btcpp() {
  for item in "${BTCPP_PREFIX:-}" /opt/ros/jazzy /opt/ros/humble /opt/ros/rolling "$WORK/btcpp"; do
    [ -n "$item" ] && [ -f "$item/share/behaviortree_cpp/cmake/behaviortree_cppConfig.cmake" -o -f "$item/lib/cmake/behaviortree_cpp/behaviortree_cppConfig.cmake" ] && { echo "$item"; return; }
  done
}
BTCPP_DIRECTORY="$(find_btcpp || true)"
# .deps に入れたものが別のタグなら入れ直す
if [ "$BTCPP_DIRECTORY" = "$WORK/btcpp" ] && [ "$(cat "$WORK/btcpp/.tag" 2>/dev/null)" != "$BTCPP_TAG" ]; then
  echo "benchmarker/.deps の BT.CPP が $BTCPP_TAG ではないので入れ直す"
  rm -rf "$WORK/btcpp" "$WORK/src/BehaviorTree.CPP" "$BUILD"
  BTCPP_DIRECTORY=""
fi
if [ -z "$BTCPP_DIRECTORY" ]; then
  say "BT.CPP $BTCPP_TAG をソースからビルド（benchmarker/.deps/btcpp）"
  source_directory="$WORK/src/BehaviorTree.CPP"
  [ -d "$source_directory" ] || git -c advice.detachedHead=false clone -q --depth 1 -b "$BTCPP_TAG" https://github.com/BehaviorTree/BehaviorTree.CPP.git "$source_directory"
  # 同梱の lexy にあるタイポが GCC 14 以降でエラーになる（-Wtemplate-body）。古い GCC は未知の -Wno-* を無視する
  cmake -S "$source_directory" -B "$source_directory/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$WORK/btcpp" \
    -DCMAKE_CXX_FLAGS="-Wno-template-body" \
    -DBUILD_TESTING=OFF -DBTCPP_UNIT_TESTS=OFF -DBTCPP_EXAMPLES=OFF -DBTCPP_BUILD_TOOLS=OFF \
    -DBTCPP_GROOT_INTERFACE=OFF -DBTCPP_SQLITE_LOGGING=OFF >/dev/null
  cmake --build "$source_directory/build"
  cmake --install "$source_directory/build" >/dev/null
  echo "$BTCPP_TAG" > "$WORK/btcpp/.tag"
  BTCPP_DIRECTORY="$WORK/btcpp"
fi
echo "BT.CPP: $BTCPP_DIRECTORY"

# ---- kodama-bench
say "build kodama-bench"
cmake -S "$BENCH" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$BTCPP_DIRECTORY" >/dev/null
cmake --build "$BUILD"
export LD_LIBRARY_PATH="$BTCPP_DIRECTORY/lib:${LD_LIBRARY_PATH:-}"

# ---- 実行
say "run $(basename "$SCENARIO")"
cd "$(dirname "$SCENARIO")"
set +e
"$BUILD/kodama-bench" "$(basename "$SCENARIO")" "$@"
code=$?
[ $code -eq 1 ] && echo "（しきい値を満たさない項目あり）"
exit $code
