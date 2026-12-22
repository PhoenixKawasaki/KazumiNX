#!/usr/bin/env bash
# 主机侧：配置 + 编译 + 跑单测（不需要 devkitPro / 不需要 Switch）
# 找不到 cmake 时，会尝试使用 Visual Studio 自带的 cmake（Windows Build Tools 就有）。
set -euo pipefail

cd "$(dirname "$0")/.."

CMAKE_BIN=""
CTEST_BIN=""

if command -v cmake >/dev/null 2>&1; then
    CMAKE_BIN="$(command -v cmake)"
    CTEST_BIN="$(command -v ctest || true)"
fi

# 回退：Visual Studio 自带 cmake（vswhere 定位）
if [[ -z "$CMAKE_BIN" ]]; then
    VSWHERE="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
    if [[ -x "$VSWHERE" ]]; then
        VSROOT="$("$VSWHERE" -latest -products '*' -property installationPath 2>/dev/null | tr -d '\r')"
        CAND="$VSROOT/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
        if [[ -x "$CAND" ]]; then
            CMAKE_BIN="$CAND"
            CTEST_BIN="$(dirname "$CAND")/ctest.exe"
            echo "使用 Visual Studio 自带 cmake: $CMAKE_BIN"
        fi
    fi
fi

if [[ -z "$CMAKE_BIN" ]]; then
    cat >&2 <<'EOF'
错误：找不到 cmake。
  安装方式（任选）：
    winget install Kitware.CMake
    dkp-pacman -S switch-cmake         # devkitPro 的 msys2 终端里
    或安装 Visual Studio Build Tools（自带 cmake + MSVC）
EOF
    exit 1
fi

GEN_ARGS=()
if [[ -n "${CMAKE_GENERATOR:-}" ]]; then
    GEN_ARGS=(-G "$CMAKE_GENERATOR")
elif [[ "$CMAKE_BIN" == *"Visual Studio"* ]]; then
    GEN_ARGS=(-G "Visual Studio 17 2022" -A x64)
fi

"$CMAKE_BIN" "${GEN_ARGS[@]}" -B build-host -DCMAKE_BUILD_TYPE=Debug
"$CMAKE_BIN" --build build-host --config Debug -j"$(nproc 2>/dev/null || echo 4)"

CTEST_BIN="${CTEST_BIN:-$(dirname "$CMAKE_BIN")/ctest}"
"$CTEST_BIN" --test-dir build-host -C Debug --output-on-failure
