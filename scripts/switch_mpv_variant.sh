#!/usr/bin/env bash
# 在 GL 版与 deko3d 版 libmpv 之间切换。
#
# 重要：两个包的 pkgname 都是 switch-libmpv，只有 pkgrel 不同，装的是同一个 libmpv.a，
#       所以**不能共存**，只能整体替换：
#         switch-libmpv 0.36.0-2  → deko3d 变体（ADR 0001 默认）
#         switch-libmpv 0.36.0-3  → GL 变体（兜底/对照）
#
# 用法（WSL 或 devkitPro msys2，需要 sudo）：
#   bash scripts/switch_mpv_variant.sh show
#   bash scripts/switch_mpv_variant.sh deko3d
#   bash scripts/switch_mpv_variant.sh gl
set -euo pipefail

BASE="${WILIWILI_RELEASE:-https://github.com/xfangfang/wiliwili/releases/download/v0.1.0}"
PKG_GL="switch-libmpv-0.36.0-3-any.pkg.tar.zst"
PKG_DK3D="switch-libmpv_deko3d-0.36.0-2-any.pkg.tar.zst"
PKG_UAM="libuam-f8c9eef01ffe06334d530393d636d69e2b52744b-1-any.pkg.tar.zst"

if [[ -z "${DEVKITPRO:-}" ]]; then
    # shellcheck disable=SC1091
    source "$(dirname "$0")/devkit_env.sh"
fi

SUDO="sudo"
[[ "$(id -u)" == "0" ]] && SUDO=""
SUDO="$SUDO dkp-pacman"

variant() {
    local ver
    ver="$($SUDO -Q switch-libmpv 2>/dev/null | awk '{print $2}' || true)"
    case "$ver" in
        *-2) echo "deko3d (switch-libmpv $ver)" ;;
        *-3) echo "gl     (switch-libmpv $ver)" ;;
        "")  echo "未安装" ;;
        *)   echo "未知版本 switch-libmpv $ver" ;;
    esac
}

fetch() {
    local f="$1"
    [[ -f "/tmp/$f" ]] || curl -fLo "/tmp/$f" "$BASE/$f"
    echo "/tmp/$f"
}

case "${1:-show}" in
    show)
        echo "当前变体: $(variant)"
        $SUDO -Q deko3d libuam 2>/dev/null || echo "(deko3d / libuam 未安装，deko3d 变体不可用)"
        ;;
    deko3d)
        $SUDO -S --needed --noconfirm deko3d
        $SUDO -U --noconfirm "$(fetch "$PKG_UAM")" "$(fetch "$PKG_DK3D")"
        echo "已切到: $(variant)"
        ;;
    gl)
        $SUDO -U --noconfirm "$(fetch "$PKG_GL")"
        echo "已切到: $(variant)"
        ;;
    *)
        sed -n '2,15p' "$0"; exit 2
        ;;
esac
