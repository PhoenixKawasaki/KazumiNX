#!/usr/bin/env bash
# 打 NSP forwarder（桌面图标，application mode 启动）。
#
# 前置：
#   - devkitPro + switch-nspmini/hacbrewpack（WSL 或 devkitPro msys2）
#   - prod.keys 放在 build-keys/prod.keys（**不要提交到仓库**，已在 .gitignore）
#
# 产出：platform/nx/forwarder/out/010ff000ffff0b01.nsp
#
# 为什么需要它：从相册/hbmenu 启动的 NRO 是 library applet，无法启动系统浏览器（web applet），
# 也拿不到完整堆内存（~3GB）。用 forwarder 从桌面启动 = application mode。
set -euo pipefail

cd "$(dirname "$0")/.."

if [[ -z "${DEVKITPRO:-}" ]]; then
    # shellcheck disable=SC1091
    source scripts/devkit_env.sh
fi

KEYSET="${KEYSET:-build-keys/prod.keys}"
if [[ ! -f "$KEYSET" ]]; then
    echo "错误：找不到 $KEYSET（从 SD 卡的 switch/prod.keys 复制过来，勿提交）" >&2
    exit 1
fi

FW=platform/nx/forwarder
TITLE_ID="${TITLE_ID:-010ff000ffff0b01}"

make -C "$FW" -j"$(nproc 2>/dev/null || echo 4)" >/dev/null
echo "forwarder elf/npdm built"

rm -rf "$FW/hacpkg" "$FW/out"
mkdir -p "$FW/hacpkg/exefs" "$FW/hacpkg/control"
cp "$FW/build/exefs/main" "$FW/hacpkg/exefs/main"
cp "$FW/build/exefs/main.npdm" "$FW/hacpkg/exefs/main.npdm"
nacptool --create KazumiNX unofficial 0.1.0 "$FW/hacpkg/control/control.nacp" >/dev/null
# 主菜单按系统语言找 icon_<Locale>.dat；只放 AmericanEnglish 在中文机子上可能显示空白图标。
# 直接把 256x256 的 icon.jpg 铺满所有语言名（每个 6KB，总共 ~90KB，值）。
for loc in AmericanEnglish Japanese BritishEnglish French German Spanish Italian Dutch            CanadianFrench Portuguese Russian Korean TraditionalChinese SimplifiedChinese            BrazilianPortuguese LatinAmericanSpanish Polish Thai; do
    cp platform/nx/icon.jpg "$FW/hacpkg/control/icon_${loc}.dat"
done

hacbrewpack -k "$KEYSET" \
    --exefsdir "$FW/hacpkg/exefs" \
    --controldir "$FW/hacpkg/control" \
    --noromfs --nologo \
    --nspdir "$FW/out" \
    --titleid "$TITLE_ID" --titlename KazumiNX >/dev/null

echo "OK: $FW/out/${TITLE_ID}.nsp"
ls -lh "$FW/out/${TITLE_ID}.nsp"
