#!/usr/bin/env bash
set -euo pipefail

ROOT="/ollmerge"
ANDROID_HOME_DIR="${ROOT}/.android"
ANDROID_SDK_ROOT="${ANDROID_HOME_DIR}/sdk"
ANDROID_JDK_ROOT="${ANDROID_HOME_DIR}/jdk-17"
ANDROID_NDK_VERSION="28.2.13676358"
ANDROID_CMAKE_VERSION="3.10.2.4988404"
ANDROID_PLATFORM="android-30"
ANDROID_BUILD_TOOLS="30.0.3"
GRADLE_VERSION="7.5.1"
GRADLE_ZIP="gradle-${GRADLE_VERSION}-bin.zip"
GRADLE_URL="https://services.gradle.org/distributions/${GRADLE_ZIP}"
GRADLE_DIR="${ANDROID_HOME_DIR}/gradle-${GRADLE_VERSION}"
CMDLINE_TOOLS_VERSION="13114758"
CMDLINE_TOOLS_ZIP="commandlinetools-linux-${CMDLINE_TOOLS_VERSION}_latest.zip"
CMDLINE_TOOLS_URL="https://dl.google.com/android/repository/${CMDLINE_TOOLS_ZIP}"
JDK_TAR_URL="https://api.adoptium.net/v3/binary/latest/17/ga/linux/x64/jdk/hotspot/normal/eclipse"
BUILD_DIR="${ROOT}/build/android"
PLUGIN_SO="${BUILD_DIR}/libOLLMERGE.so"
CONFIG_SO="${BUILD_DIR}/config.yaml"
TMP_CMDLINE_DIR="/tmp/ollmerge-android-cmdline"
TMP_GRADLE_DIR="/tmp/ollmerge-gradle"

if [[ ! -d "${ROOT}" ]]; then
  echo "[FAIL] missing ${ROOT} mount" >&2
  exit 1
fi

mkdir -p "${ANDROID_HOME_DIR}" "${ANDROID_SDK_ROOT}/cmdline-tools"

if [[ ! -x "${ANDROID_JDK_ROOT}/bin/java" ]]; then
  rm -rf "${ANDROID_JDK_ROOT}"
  mkdir -p "${ANDROID_JDK_ROOT}"
  curl -fL "${JDK_TAR_URL}" | tar -xz --strip-components=1 -C "${ANDROID_JDK_ROOT}"
fi

if [[ ! -x "${ANDROID_SDK_ROOT}/cmdline-tools/latest/bin/sdkmanager" ]]; then
  rm -rf "${ANDROID_SDK_ROOT}/cmdline-tools/latest" "/tmp/${CMDLINE_TOOLS_ZIP}" "${TMP_CMDLINE_DIR}"
  mkdir -p "${TMP_CMDLINE_DIR}"
  curl -fL "${CMDLINE_TOOLS_URL}" -o "/tmp/${CMDLINE_TOOLS_ZIP}"
  unzip -q "/tmp/${CMDLINE_TOOLS_ZIP}" -d "${TMP_CMDLINE_DIR}"
  mv "${TMP_CMDLINE_DIR}/cmdline-tools" "${ANDROID_SDK_ROOT}/cmdline-tools/latest"
  rm -rf "${TMP_CMDLINE_DIR}" "/tmp/${CMDLINE_TOOLS_ZIP}"
fi

if [[ ! -x "${GRADLE_DIR}/bin/gradle" ]]; then
  rm -rf "${GRADLE_DIR}" "/tmp/${GRADLE_ZIP}" "${TMP_GRADLE_DIR}"
  mkdir -p "${TMP_GRADLE_DIR}"
  curl -fL "${GRADLE_URL}" -o "/tmp/${GRADLE_ZIP}"
  unzip -q "/tmp/${GRADLE_ZIP}" -d "${TMP_GRADLE_DIR}"
  mv "${TMP_GRADLE_DIR}/gradle-${GRADLE_VERSION}" "${GRADLE_DIR}"
  rm -rf "${TMP_GRADLE_DIR}" "/tmp/${GRADLE_ZIP}"
fi

export JAVA_HOME="${ANDROID_JDK_ROOT}"
export PATH="${ANDROID_SDK_ROOT}/cmdline-tools/latest/bin:${ANDROID_SDK_ROOT}/platform-tools:${PATH}"

set +o pipefail
yes | sdkmanager --sdk_root="${ANDROID_SDK_ROOT}" --licenses >/dev/null
set -o pipefail
sdkmanager --sdk_root="${ANDROID_SDK_ROOT}" \
  "platform-tools" \
  "platforms;${ANDROID_PLATFORM}" \
  "build-tools;${ANDROID_BUILD_TOOLS}" \
  "ndk;${ANDROID_NDK_VERSION}" \
  "cmake;${ANDROID_CMAKE_VERSION}"

NDK_ROOT="${ANDROID_SDK_ROOT}/ndk/${ANDROID_NDK_VERSION}"
NDK_TOOLCHAIN="${NDK_ROOT}/toolchains/llvm/prebuilt/linux-x86_64"
NDK_BIN="${NDK_TOOLCHAIN}/bin"
NDK_CLANG="${NDK_BIN}/clang"
NDK_CLANGXX="${NDK_BIN}/clang++"

if [[ ! -x "${NDK_CLANG}" || ! -x "${NDK_CLANGXX}" ]]; then
  echo "[FAIL] missing NDK clang toolchain in ${NDK_TOOLCHAIN}" >&2
  exit 1
fi

if [[ ! -x "${NDK_BIN}/clang.ndk.orig" ]]; then
  cp --remove-destination "${NDK_CLANG}" "${NDK_BIN}/clang.ndk.orig"
fi
if [[ ! -x "${NDK_BIN}/clang++.ndk.orig" ]]; then
  cp --remove-destination "${NDK_CLANGXX}" "${NDK_BIN}/clang++.ndk.orig"
fi

cp --remove-destination "${NDK_BIN}/clang.ndk.orig" "${NDK_CLANG}"
cp --remove-destination "${NDK_BIN}/clang++.ndk.orig" "${NDK_CLANGXX}"

cat > "${NDK_CLANG}" <<'EOF_CLANG'
#!/usr/bin/env bash
set -euo pipefail
NDK_BIN_DIR="$(cd "$(dirname "$0")" && pwd)"
NDK_ROOT="$(cd "${NDK_BIN_DIR}/.." && pwd)"
RESOURCE_DIR="${NDK_ROOT}/lib/clang/19"
ANDROID_LIB_DIR="${RESOURCE_DIR}/lib/linux/aarch64"
exec /usr/lib/llvm-19/bin/clang \
  -Wno-unused-command-line-argument \
  -resource-dir="${RESOURCE_DIR}" \
  -rtlib=compiler-rt \
  -unwindlib=libunwind \
  -B"${NDK_BIN_DIR}" \
  -L"${ANDROID_LIB_DIR}" \
  -Wl,-L,"${ANDROID_LIB_DIR}" \
  "$@"
EOF_CLANG

cat > "${NDK_CLANGXX}" <<'EOF_CLANGXX'
#!/usr/bin/env bash
set -euo pipefail
NDK_BIN_DIR="$(cd "$(dirname "$0")" && pwd)"
NDK_ROOT="$(cd "${NDK_BIN_DIR}/.." && pwd)"
RESOURCE_DIR="${NDK_ROOT}/lib/clang/19"
ANDROID_LIB_DIR="${RESOURCE_DIR}/lib/linux/aarch64"
exec /usr/lib/llvm-19/bin/clang++ \
  -Wno-unused-command-line-argument \
  -resource-dir="${RESOURCE_DIR}" \
  -rtlib=compiler-rt \
  -unwindlib=libunwind \
  -B"${NDK_BIN_DIR}" \
  -L"${ANDROID_LIB_DIR}" \
  -Wl,-L,"${ANDROID_LIB_DIR}" \
  "$@"
EOF_CLANGXX

chmod +x "${NDK_CLANG}" "${NDK_CLANGXX}"

rm -rf "${BUILD_DIR}"
mkdir -p "${BUILD_DIR}"

cmake -S "${ROOT}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=/usr/bin/clang-19 \
  -DCMAKE_CXX_COMPILER=/usr/bin/clang++-19 \
  -DCMAKE_PREFIX_PATH=/usr/lib/llvm-19/lib/cmake/llvm

cmake --build "${BUILD_DIR}" --target OLLMERGE -j"$(nproc)"
cp "${ROOT}/config/config.yaml" "${CONFIG_SO}"

echo "[OK] sdk=${ANDROID_SDK_ROOT}"
echo "[OK] jdk=${ANDROID_JDK_ROOT}"
echo "[OK] gradle=${GRADLE_DIR}/bin/gradle"
echo "[OK] plugin=${PLUGIN_SO}"
echo "[OK] config=${CONFIG_SO}"
