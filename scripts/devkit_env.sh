#!/usr/bin/env bash
# devkitPro 环境变量（可 source）。
#   - WSL / Linux：/opt/devkitpro（devkitpro-pacman 默认安装位置）
#   - Windows devkitPro msys2：通常已由环境自带，本脚本不覆盖
#
# 用法：source scripts/devkit_env.sh
#   或：. scripts/devkit_env.sh && bash scripts/build_switch.sh

if [[ -n "${DEVKITPRO:-}" && -d "${DEVKITPRO}" ]]; then
    :  # 已有有效值，尊重现状
elif [[ -d /opt/devkitpro ]]; then
    export DEVKITPRO=/opt/devkitpro
else
    echo "警告：找不到 devkitPro（既无 \$DEVKITPRO，也无 /opt/devkitpro）" >&2
    return 1 2>/dev/null || exit 1
fi

export DEVKITA64="${DEVKITA64:-$DEVKITPRO/devkitA64}"
export DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"

case ":$PATH:" in
    *":$DEVKITPRO/tools/bin:"*) ;;
    *) export PATH="$DEVKITPRO/tools/bin:$DEVKITA64/bin:$PATH" ;;
esac

# 便利命令
alias dkp='dkp-pacman'
