#!/usr/bin/env bash
set -euo pipefail

ROOT="/ollmerge"
BUILD_DIR="${ROOT}/build/linux"
PLUGIN_SO="${BUILD_DIR}/libOLLMERGE.so"
CONFIG_SO="${BUILD_DIR}/config.yaml"

if [[ ! -d "${ROOT}" ]]; then
  echo "[FAIL] missing ${ROOT} mount" >&2
  exit 1
fi

rm -rf "${BUILD_DIR}"
mkdir -p "${BUILD_DIR}"

cmake -S "${ROOT}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=/usr/bin/clang-19 \
  -DCMAKE_CXX_COMPILER=/usr/bin/clang++-19 \
  -DCMAKE_PREFIX_PATH=/usr/lib/llvm-19/lib/cmake/llvm

cmake --build "${BUILD_DIR}" --target OLLMERGE -j"$(nproc)"
cp "${ROOT}/config/config.yaml" "${CONFIG_SO}"

echo "[OK] plugin=${PLUGIN_SO}"
echo "[OK] config=${CONFIG_SO}"
