#!/bin/sh
# curl -fsSL https://raw.githubusercontent.com/doguto/kodama/main/install.sh | sh
#   KODAMA_VERSION  取得するタグかブランチ（既定 v1.0.0）
#   PREFIX          入れ先（既定 ~/.local）
set -eu

version="${KODAMA_VERSION:-v1.0.0}"
prefix="${PREFIX:-$HOME/.local}"

for command in curl tar cmake; do
  command -v "$command" >/dev/null 2>&1 || { echo "kodama: $command is required" >&2; exit 1; }
done

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

echo "kodama: downloading $version"
curl -fsSL "https://github.com/doguto/kodama/archive/$version.tar.gz" | tar -xz -C "$work" --strip-components=1

cmake -S "$work/kodama" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DKODAMA_BUILD_TESTS=OFF -DCMAKE_INSTALL_PREFIX="$prefix"
cmake --build "$work/build" --parallel
cmake --install "$work/build"

echo "kodama: installed to $prefix"
