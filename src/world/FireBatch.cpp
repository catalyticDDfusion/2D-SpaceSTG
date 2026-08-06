#include "FireBatch.h"
#include "../entities/Missile.h"

FireBatch::FireBatch(int id, const Body* tgt, unsigned long long tgtId, int count)
    : batchId(id), target(tgt), targetId(tgtId), totalCount(count)
{
}

void FireBatch::update(const std::list<Missile>& allMissiles) {
    if (m_dead) return;

    int found = 0, alive = 0;
    bool targetAlive = (targetId == 0);  // 无 ID 目标（对舰批次）默认视为存活
    for (const auto& m : allMissiles) {
        if (m.getId() == targetId) {
            if (!m.isDead()) targetAlive = true;
        }
        if (m.m_batchId != batchId) continue;
        found++;
        if (!m.isDoomed() && !m.isDead()) alive++;
    }

    // ★ 目标已死亡/已销毁 → 批次立即作废
    //   （防弹药耗尽导致批次永不死亡，该目标被永久放弃拦截）
    if (!targetAlive) { m_dead = true; return; }

    // 全部发射完毕 && 没有存活拦截弹 → 批次死亡
    if (found >= totalCount && alive == 0)
        m_dead = true;
}
