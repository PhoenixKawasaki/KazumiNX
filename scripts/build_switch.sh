#!/usr/bin/env bash
# Switch 侧：用 devkitA64 交叉编译 core。
# 在 WSL（devkitPro 装在 /opt/devkitpro）或 devkitPro msys2 终端里都能跑：
#   bash scripts/build_switch.sh
set -euo pipefail

cd "$(dirname "$0")/.."

if [[ -z "${DEVKITPRO:-}" ]]; then
    # shellcheck disable=SC1091
    source scripts/devkit_env.sh
fi

if [[ ! -d "${DEVKITPRO}" ]]; then
    echo "错误：DEVKITPRO=$DEVKITPRO 不存在。" >&2
    exit 1
fi

TOOLCHAIN_FILE="$DEVKITPRO/cmake/Switch.cmake"
if [[ ! -f "$TOOLCHAIN_FILE" ]]; then
    echo "错误：找不到 $TOOLCHAIN_FILE（dkp-pacman -S switch-cmake）" >&2
    exit 1
fi

if ! command -v aarch64-none-elf-g++ >/dev/null 2>&1; then
    echo "错误：aarch64-none-elf-g++ 不在 PATH（dkp-pacman -S devkitA64）" >&2
    exit 1
fi

ui_test=OFF
fixtures=OFF
package=build-switch/KazumiNX.nro
if [[ ${1:-} == --fixtures ]]; then
    ui_test=ON
    fixtures=ON
    package=build-switch/KazumiNX-fixtures.nro
elif [[ ${1:-} == --replay ]]; then
    ui_test=ON
    package=build-switch/KazumiNX-replay.nro
fi

cmake -B build-switch \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN_FILE" \
    -DCMAKE_BUILD_TYPE=Release \
    -DKAZUMINX_SWITCH=ON \
    -DKAZUMINX_UI_TEST="$ui_test" \
    -DKAZUMINX_FIXTURES="$fixtures"

cmake --build build-switch -j"$(nproc 2>/dev/null || echo 4)"

echo
ls -lh "$package"
echo "OK: $package"
