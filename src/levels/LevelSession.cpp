#include "LevelSession.h"

namespace {

// 结算定格延迟（秒）：判定结束后世界再正常跑这么久（余韵：让最后的爆炸/漂移播完），
// 到点即定格，然后才画结算面板。
constexpr float kEndFreezeDelay_s = 1.f;

}  // namespace

namespace Levels {

// ── 开局 ──
void LevelSession::begin(const LevelDef& level) {
    m_director.reset(level);

    // 全部归零：本对象可能被复用重开，上一局的战损与计时不能带进本局。
    m_result         = LevelResult{};
    m_elapsed_s      = 0.f;
    m_endDelay_s     = 0.f;
    m_frozen         = false;
    m_endTriggered   = false;
    m_playerLost     = false;
}

// ── 每帧 ──
LevelSession::Tick LevelSession::tick(float dt, const TelemetrySnapshot& snap,
                                      bool playerDown) {
    Tick t;

    // ── 结束判定：关卡条件达成【或】玩家阵亡，先到先算 ──
    // ★ 玩家阵亡不是一条 endCond（CondType 里没有表达它的类型），故在此补一路。
    //   玩家死后成为残骸但装甲几何完整保留 → 结算采样照采无误。
    // ★ 玩家阵亡即任务失败：只要这一帧玩家是死的就判败 —— 同帧互毁
    //   （也刚好全灭敌舰）也算败，关卡条件不翻盘。
    const bool levelDone = m_director.update(snap);
    if (!m_endTriggered && (levelDone || playerDown)) {
        m_endTriggered = true;
        m_playerLost   = playerDown;
        t.justFinished = true;
        m_endDelay_s   = kEndFreezeDelay_s;
    }

    // ── 用时累计 ──
    // 走模拟 dt（已被 Game cap 在 0.1s），与物理推进同源，不用真实帧时间。
    // 暂停期间 StateMachine 只更新栈顶状态（PausedState 压栈）→ 本函数不被调用 → 不计。
    // 结束帧起停止累计：之后世界仍在演，但结算数据已冻结。
    if (!m_endTriggered)
        m_elapsed_s += dt;

    // ── 定格倒计时 ──
    if (m_endDelay_s > 0.f) {
        m_endDelay_s -= dt;
        if (m_endDelay_s <= 0.f) {
            m_endDelay_s = 0.f;
            m_frozen     = true;
            t.justFroze  = true;   // 面板由调用方在这一帧弹出
        }
    }

    return t;
}

// ── 结束采样回填 ──
void LevelSession::finish(int levelId, const SideStats& player, const SideStats& enemy) {
    m_result.levelId   = levelId;
    m_result.elapsed_s = m_elapsed_s;
    m_result.player    = player;
    m_result.enemy     = enemy;
}

}  // namespace Levels
