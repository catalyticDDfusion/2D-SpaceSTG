#pragma once
#include <list>

class Body;
class Missile;

// ============================================================
// FireBatch — 一个拦截批次（统一拦截弹 / 反舰弹）
// ============================================================

class FireBatch {
public:
    int         batchId;      // 唯一 ID，打在所属导弹上
    unsigned long long targetId;  // ★ 目标稳定 ID（防悬空指针 + ABA）
    int         totalCount;
    bool        horizontal;   // true = 弹架批次（占全局计数）；false = 斜发 1 发

    FireBatch(int id, unsigned long long tgtId, int count, bool horiz);

    void update(const std::list<Missile>& allMissiles);

    bool isDead()  const { return m_dead; }
    bool isAlive() const { return !m_dead; }

private:
    bool m_dead = false;
};
