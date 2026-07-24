#include "FireBatch.h"
#include "../entities/Missile.h"

FireBatch::FireBatch(int id, const Body* tgt, int count)
    : batchId(id), target(tgt), totalCount(count)
{
}

void FireBatch::update(const std::list<Missile>& allMissiles) {
    if (m_dead) return;

    int found = 0, alive = 0;
    for (const auto& m : allMissiles) {
        if (m.m_batchId != batchId) continue;
        found++;
        if (!m.isDoomed() && !m.isDead()) alive++;
    }

    // 全部发射完毕 && 没有存活拦截弹 → 批次死亡
    if (found >= totalCount && alive == 0)
        m_dead = true;
}
