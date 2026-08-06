#pragma once
#include <list>

class Body;
class Missile;

// ============================================================
// FireBatch — 一个拦截批次（统一拦截弹 / 反舰弹）
// ============================================================
// 维护本批次内导弹的存活状态。全部 isDoomed 或 isDead 即判定批次死亡。
// 批次死亡后 FireControl 可重建新批次（补发）。
// ============================================================

class FireBatch {
public:
    int         batchId;      // 唯一 ID，打在所属导弹上
    const Body* target;       // 威胁目标（仅用于展示，判定存活用 targetId）
    unsigned long long targetId;  // ★ 目标稳定 ID（防悬空指针 + ABA）
    int         totalCount;   // 批次总发数

    FireBatch(int id, const Body* tgt, unsigned long long tgtId, int count);

    /// 扫描 allMissiles，统计本批次存活导弹（!isDoomed() && !isDead()）
    /// 全部发射完毕 && 全部失效 → dead = true
    void update(const std::list<Missile>& allMissiles);

    bool isDead()  const { return m_dead; }
    bool isAlive() const { return !m_dead; }

private:
    bool m_dead = false;
};
