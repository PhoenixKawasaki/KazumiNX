#!/usr/bin/env bash
# 环境自检：先跑这个，把输出贴出来就能定位 90% 的"跑不起来"。
set -uo pipefail

echo "===== nxanime 环境自检 ====="
echo "bash       : ${BASH_VERSION:-?}  ($0)"
echo "kernel     : $(uname -s -r 2>/dev/null)"
echo "pwd        : $PWD"

case "$(uname -s 2>/dev/null)" in
    *Microsoft*|*WSL*)
        echo "!! 你在 WSL 里。本项目的构建要跑在【Windows 侧】："
        echo "   优先 devkitPro 自带的 msys2 终端；或 Git Bash。"
        echo "   WSL 里能跑的前提是 devkitPro 装在 WSL 内部（多数人不是这样）。"
        ;;
esac

echo
echo "----- 工具 -----"
for t in git cmake make ninja g++ clang++ cl curl dkp-pacman pacman; do
    p="$(command -v "$t" 2>/dev/null || true)"
    printf "%-10s: %s\n" "$t" "${p:-缺失}"
done

echo
echo "----- devkitPro -----"
if [[ -n "${DEVKITPRO:-}" ]]; then
    echo "DEVKITPRO : $DEVKITPRO"
    [[ -d "$DEVKITPRO/libnx" ]] && echo "libnx     : OK" || echo "libnx     : 缺失"
    if [[ -f "$DEVKITPRO/portlibs/switch/lib/libmpv.a" ]]; then
        echo "libmpv.a  : OK"
    else
        echo "libmpv.a  : 缺失 → 跑 scripts/fetch_switch_deps.sh"
    fi
else
    echo "DEVKITPRO : <未设置> → 用 devkitPro pacman 安装后重开其 msys2 终端"
fi

echo
echo "----- 建议 -----"
command -v cmake >/dev/null || echo "缺 cmake    : winget install Kitware.CMake  （或 dkp-pacman -S switch-cmake）"
if ! command -v g++ >/dev/null && ! command -v clang++ >/dev/null && ! command -v cl >/dev/null; then
    echo "缺 C++ 编译器: 装 Visual Studio Build Tools(C++ 工作负载) 或 MSYS2 mingw-w64-gcc"
fi
command -v dkp-pacman >/dev/null || echo "缺 dkp-pacman: https://github.com/devkitPro/pacman/releases"
