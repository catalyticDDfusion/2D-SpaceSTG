#!/usr/bin/env bash
# ============================================================
# tools/check_layers.sh —— 分层纪律检查
# ============================================================
# 目的：把 ARCHITECTURE.md 的分层规则变成【构建时可自动检查】的断言。
#       靠自觉遵守的架构约定一定会腐化，能自动报错的才不会。
#
# 用法：  bash tools/check_layers.sh [源码根目录]
#         默认 codeRemake/src（重写目标）
#         bash tools/check_layers.sh src   ← 对旧代码跑，看它违反哪些规则
# 退出码：0 = 全部通过；1 = 有违规（CI / 构建脚本里应当据此中断）
#
# ★ 目录尚未创建时该层自动跳过（fail-open）—— 重写初期分层是逐步落地的，
#   本脚本的职责是"防止新写的代码违反规则"，不是"要求结构立刻完整"。
# ============================================================

set -uo pipefail

cd "$(dirname "$0")/.." || exit 1

ROOT="${1:-codeRemake/src}"

fail=0
checked=0

# chk <描述> <正则> <相对路径...>
chk() {
    local desc="$1" pat="$2"; shift 2
    # 过滤出实际存在的目录，全部不存在则跳过该条
    local exist=()
    for p in "$@"; do [ -d "$p" ] && exist+=("$p"); done
    [ ${#exist[@]} -eq 0 ] && return 0

    checked=$((checked + 1))
    local out
    if out=$(grep -rnE "$pat" "${exist[@]}" --include='*.h' --include='*.hpp' --include='*.cpp' 2>/dev/null) && [ -n "$out" ]; then
        echo "✗ 违反分层：$desc"
        echo "$out" | sed 's/^/    /'
        echo
        fail=1
    fi
}

echo "=== 分层纪律检查（根目录：$ROOT）==="
echo

# ── 规则 1：sim 层不得触碰 SFML 图形/窗口/音频 ──
#    这是"引擎化"的第一道闸：物理层必须能脱离 SFML 编译。
chk "sim 层禁止 SFML Graphics/Window/Audio" \
    '#include[[:space:]]*<SFML/(Graphics|Window|Audio)' \
    "$ROOT/core" "$ROOT/contract" "$ROOT/sim"

# ── 规则 2：core / contract 是纯数据叶子层 ──
chk "core/contract 禁止依赖任何上层" \
    '#include[[:space:]]*"(sim|content|cmd|input|render|platform|ui|game)/' \
    "$ROOT/core" "$ROOT/contract"

# ── 规则 3：content 不得反向依赖仿真 ──
#    （旧代码 ShipConfig 里塞了 ControlDef 被 Cmd 层反向引用，就是这类渗漏）
chk "content 禁止依赖 sim 及以上" \
    '#include[[:space:]]*"(sim|cmd|input|render|platform|ui|game)/' \
    "$ROOT/content"

# ── 规则 4：cmd 与 sim 互不依赖，只通过 contract 通话 ──
#    sim 收 ShipCommand、cmd 读 TelemetrySnapshot —— 直接互相包含必成环。
chk "cmd 禁止依赖 sim" '#include[[:space:]]*"sim/' "$ROOT/cmd"
chk "sim 禁止依赖 cmd" '#include[[:space:]]*"cmd/' "$ROOT/sim"

# ── 规则 5：cmd 不得依赖 input / platform ──
#    cmd 的判据是【输出 ShipCommand + 只读】，不是【读了键鼠】——
#    敌人 EnemyCmd 就没有输入（读遥测做 AI 决策）。见 ARCHITECTURE.md §1.1。
#    ★ 硬约束来自黄金回放（§6.1）：回放喂的是录制好的 InputSnapshot，
#      全程不开窗口。cmd 一旦碰到 sf::RenderWindow，回放就跑不起来。
chk "cmd 禁止依赖 input/platform" \
    '#include[[:space:]]*"(input|platform)/' \
    "$ROOT/cmd"

# ── 规则 6：render 不得反向依赖 ui/game ──
chk "render 禁止依赖 ui/game" \
    '#include[[:space:]]*"(ui|game)/' \
    "$ROOT/render"

# ── 规则 7：sim 层不得持有 SFML 图形类型（★ 引擎化的真正保证）──
#    规则 1 只挡 include，挡不住"类型经 contract/ 头文件中转"的绕行。
chk "sim 层禁止 sf:: 图形类型成员" \
    '\bsf::(VertexArray|VertexBuffer|Sprite|Texture|Shader|RenderWindow|RenderTexture|RenderTarget|Font|Text|Shape|RectangleShape|CircleShape|ConvexShape|View|Transformable|Drawable)\b' \
    "$ROOT/core" "$ROOT/contract" "$ROOT/sim"

# ── 规则 8：input 不得依赖仿真与表现 ──
chk "input 禁止依赖 sim/render/ui/game" \
    '#include[[:space:]]*"(sim|render|ui|game)/' \
    "$ROOT/input"

if [ "$checked" -eq 0 ]; then
    echo "(尚无任何目标目录，跳过检查 —— 分层正在逐步落地)"
    echo
    exit 0
fi

if [ "$fail" -eq 0 ]; then
    echo "✓ 全部通过（已检查 $checked 条规则）"
else
    echo "✗ 存在分层违规，见上。参考 codeRemake/ARCHITECTURE.md §2"
fi
echo
exit $fail
