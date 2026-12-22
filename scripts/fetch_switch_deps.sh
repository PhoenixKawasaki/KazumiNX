#!/usr/bin/env bash
# 安装 wiliwili 预编译的 Switch 依赖（deko3d 版 libmpv + 带 mbedtls/crypto 的 ffmpeg + NSP 打包工具）
#
# 为什么不用官方包：devkitPro 官方 switch-ffmpeg / switch-libmpv 协议被裁、无 mbedtls，
# 播不了网络视频（HLS / https / AES-128）。详见 PORTING_PLAN.md §2。
#
# 用法：
#   bash scripts/fetch_switch_deps.sh              # deko3d 版（默认，ADR 0001）
#   bash scripts/fetch_switch_deps.sh --with-gl    # 额外装 GL 版 libmpv（兜底对照）
set -euo pipefail

BASE="${WILIWILI_RELEASE:-https://github.com/xfangfang/wiliwili/releases/download/v0.1.0}"
WITH_GL=0

for arg in "$@"; do
    case "$arg" in
        --with-gl) WITH_GL=1 ;;
        -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
        *) echo "未知参数: $arg" >&2; exit 2 ;;
    esac
done

command -v dkp-pacman >/dev/null 2>&1 || {
    echo "错误：找不到 dkp-pacman（请先安装 devkitPro pacman 环境）" >&2
    exit 1
}

echo "==> 卸载会冲突的官方包（若存在）"
dkp-pacman -R --noconfirm switch-libmpv switch-ffmpeg 2>/dev/null || true

echo "==> 安装工具链/基础包"
dkp-pacman -S --needed --noconfirm switch-cmake switch-zlib switch-bzip2 \
    switch-freetype switch-harfbuzz switch-libass switch-dav1d \
    switch-mbedtls switch-curl switch-libwebp switch-mesa switch-glm deko3d 2>/dev/null || \
    echo "   （部分包可能已存在或名称不同，继续）"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

PKGS=(
    "switch-ffmpeg-7.1-1-any.pkg.tar.zst"
    "switch-nspmini-48d4fc2-1-any.pkg.tar.xz"
    "hacBrewPack-3.05-1-any.pkg.tar.zst"
    "libuam-f8c9eef01ffe06334d530393d636d69e2b52744b-1-any.pkg.tar.zst"
)

if [[ "$WITH_GL" == "1" ]]; then
    PKGS+=(
        "switch-libmpv-0.36.0-3-any.pkg.tar.zst"
        "switch-libmpv_deko3d-0.36.0-2-any.pkg.tar.zst"
    )
else
    PKGS+=("switch-libmpv_deko3d-0.36.0-2-any.pkg.tar.zst")
fi

echo "==> 下载并安装 wiliwili 预编译包"
for pkg in "${PKGS[@]}"; do
    echo "    - $pkg"
    curl -fLo "$WORK/$pkg" "$BASE/$pkg"
done

if ! dkp-pacman -U --noconfirm "$WORK"/*.pkg.tar.*; then
    cat <<'EOF' >&2

安装失败。多半是缺依赖（deko3d 版 mpv 需要 deko3d / libuam / lua）。
请先执行：
    dkp-pacman -S --needed switch-liblua51 deko3d switch-glm
（若是包名不同，用 `dkp-pacman -Ss lua` 查一下真实名字）
然后再重跑本脚本。
EOF
    exit 1
fi

echo
echo "==> 校验"
dkp-pacman -Q 2>/dev/null | grep -E "ffmpeg|libmpv|deko3d|libuam|nspmini|hacBrewPack" || true
[[ -f "${DEVKITPRO:-/opt/devkitpro}/portlibs/switch/lib/libmpv.a" ]] && echo "libmpv.a OK" || \
    echo "警告：没找到 portlibs/switch/lib/libmpv.a"

cat <<'EOF'

已知注意事项：
1) 我们自己必须在 romfs 里带 CA bundle（不要像 wiliwili 那样默认关闭 TLS 校验）。
2) 官方 switch-ffmpeg/switch-libmpv 已被替换，不要再用 dkp-pacman -S 装回来。
3) deko3d 路线已知偶发崩溃 → 见 docs/adr/0001 的崩溃可观测性要求。
EOF
