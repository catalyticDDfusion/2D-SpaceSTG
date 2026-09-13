#include "LevelDirector.h"
#include "ConditionEval.h"

namespace Levels {

void LevelDirector::reset(const LevelDef& level) {
    m_level = &level;
    m_stepDone.assign(level.steps.size(), 0);
    m_stepIndex = 0;
    m_finished  = false;
}

const Condition* LevelDirector::currentStep() const {
    if (!m_level) return nullptr;
    if (m_stepIndex >= m_level->steps.size()) return nullptr;
    return &m_level->steps[m_stepIndex];
}

bool LevelDirector::update(const TelemetrySnapshot& snap) {
    if (m_finished || !m_level) return false;

    // ── track 1：每帧全查 + 锁存（抢跑记账）──
    for (std::size_t i = 0; i < m_level->steps.size(); ++i) {
        if (!m_stepDone[i] && evalCondition(m_level->steps[i], snap)) {
            m_stepDone[i] = 1;
        }
    }
    // 显示指针前移：跳过已完成的步（本帧刚完成的，或先前抢跑记账的）
    while (m_stepIndex < m_stepDone.size() && m_stepDone[m_stepIndex]) {
        ++m_stepIndex;
    }

    // ── track 2：每帧重算，任一成立即结束 ──
    for (const Condition& c : m_level->endConds) {
        if (evalCondition(c, snap)) {
            m_finished = true;
            return true;
        }
    }

    // ── track 1 走完 = 结束（OR 语义）。
    //    ★ steps 为空不算"走完"：空区间恒真，否则无步骤的关卡一进就结束。──
    if (!m_level->steps.empty() && m_stepIndex >= m_level->steps.size()) {
        m_finished = true;
        return true;
    }

    return false;
}

}  // namespace Levels
