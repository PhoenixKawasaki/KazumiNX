#!/usr/bin/env bash
# 构建 ECH 阶段1 探针（tests/ech_probe）→ build-ech-probe/KazumiNX-ech-probe.nro
# 在 WSL（devkitPro 装在 /opt/devkitpro）运行：bash scripts/build_ech_probe.sh
# 前置：docs/boringssl-scripts/bs_cross_build_st.sh 已产出 build-nx-st 静态库。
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

cmake -B build-ech-probe -S tests/ech_probe \
    -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/Switch.cmake" \
    -DCMAKE_BUILD_TYPE=Release

cmake --build build-ech-probe -j"$(nproc 2>/dev/null || echo 4)"

echo
ls -lh build-ech-probe/KazumiNX-ech-probe.nro
echo "OK: build-ech-probe/KazumiNX-ech-probe.nro"
