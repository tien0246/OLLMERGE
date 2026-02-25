#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LLVM_CMAKE_DIR="/usr/lib/llvm-19/lib/cmake/llvm"
if [[ ! -d "${LLVM_CMAKE_DIR}" ]]; then
  LLVM_CMAKE_DIR="/usr/lib/llvm-19/cmake"
fi

cd "${ROOT}"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="${LLVM_CMAKE_DIR}" -DCMAKE_C_COMPILER=clang-19 -DCMAKE_CXX_COMPILER=clang++-19
cmake --build build --target OLLMERGE -j"$(nproc)"
cp config/config.yaml build/config.yaml
mkdir -p test

if [[ ! -d test/curl/.git ]]; then
  if git -C "${ROOT}" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    git -C "${ROOT}" submodule update --init --recursive test/curl || true
  fi
fi

if [[ ! -d test/curl/.git ]]; then
  if [[ -d test/curl ]]; then
    echo "test/curl exists but is not a git checkout" >&2
    exit 1
  fi
  git clone --depth 1 https://github.com/curl/curl.git test/curl
fi

echo "[OK] plugin=$(cd build && pwd)/libOLLMERGE.so"
echo "[OK] config=$(cd build && pwd)/config.yaml"
echo "[OK] curl=$(cd test/curl && pwd)"