#include "TrackStore.h"
#include "../entities/Missile.h"
#include <cmath>
#include <algorithm>

// ============================================================
// refresh — 增量维护航迹
// ============================================================

void TrackStore::refresh(const std::list<Missile>& allMissiles,
                          int selfOwnerType,
                          sf::Vector2f hostPos, sf::Vector2f hostVel,
                          float phi) {
    m_selfOwnerType = selfOwnerType;

    // ── 1. 清理死亡导弹 + 拦截弹（不进入威胁筛查）──
    m_tracks.remove_if([](const SensorTrack& t) {
        return !t.ptr || t.ptr->isDead() || t.ptr->isInterceptor();
    });

    // ── 2. 更新存量航迹参数 ──
    for (auto& t : m_tracks) {
        sf::Vector2f relPos = t.ptr->getPosition() - hostPos;
        sf::Vector2f relVel = t.ptr->getVelocity() - hostVel;
        float dist2 = relPos.x * relPos.x + relPos.y * relPos.y;
        float dist  = std::sqrt(dist2);
        float relSpeed2 = relVel.x * relVel.x + relVel.y * relVel.y;
        float relSpeed  = std::sqrt(relSpeed2);

        t.position     = t.ptr->getPosition();
        t.velocity     = t.ptr->getVelocity();
        t.distance     = dist;

        if (dist < 0.001f || relSpeed < 0.001f) {
            t.sinTheta      = 0.f;
            t.closingSpeed  = 0.f;
            t.timeToClosest = 1e9f;
            t.closestDist   = 0.f;
            continue;
        }

        float cross   = std::abs(relPos.x * relVel.y - relPos.y * relVel.x);
        t.sinTheta    = cross / (dist * relSpeed);
        t.closingSpeed = -(relPos.x * relVel.x + relPos.y * relVel.y) / dist;

        float dot     = relPos.x * relVel.x + relPos.y * relVel.y;
        float t_closest = -dot / relSpeed2;
        t.timeToClosest = (t_closest >= 0.f) ? t_closest : 1e9f;

        // 最近点距离
        sf::Vector2f closestPoint = relPos + relVel * t.timeToClosest;
        t.closestDist = std::sqrt(closestPoint.x * closestPoint.x +
                                   closestPoint.y * closestPoint.y);
    }

    // ── 2b. 剔除正在远离的导弹（不再构成威胁）──
    m_tracks.remove_if([](const SensorTrack& t) {
        return t.closingSpeed < 0.f;
    });

    // ── 3. 追加新出现的有威胁导弹 ──
    for (const auto& m : allMissiles) {
        if (m.isDead()) continue;
        if (m.ownerType == selfOwnerType) continue;
        if (m.isInterceptor()) continue;  // 拦截弹不进入威胁筛查（只撞自己的 m_target）

        // 检查是否已在航迹中
        bool exists = false;
        for (const auto& t : m_tracks) {
            if (t.ptr == &m) { exists = true; break; }
        }
        if (exists) continue;

        sf::Vector2f relPos = m.getPosition() - hostPos;
        sf::Vector2f relVel = m.getVelocity() - hostVel;
        float dist2  = relPos.x * relPos.x + relPos.y * relPos.y;
        float dist   = std::sqrt(dist2);
        float relSpeed2 = relVel.x * relVel.x + relVel.y * relVel.y;
        float relSpeed  = std::sqrt(relSpeed2);

        if (relSpeed < 100.f) continue;  // 相对速度过低，不构成威胁
        if (dist < 0.001f) continue;

        float cross    = std::abs(relPos.x * relVel.y - relPos.y * relVel.x);
        float sinTheta = cross / (dist * relSpeed);
        if (sinTheta > phi) continue;    // theta 过大，不在碰撞航线上

        float dot       = relPos.x * relVel.x + relPos.y * relVel.y;
        float t_closest = -dot / relSpeed2;
        if (t_closest < 0.f) continue;   // 正在远离

        sf::Vector2f closestPoint = relPos + relVel * t_closest;
        float closestDist = std::sqrt(closestPoint.x * closestPoint.x +
                                       closestPoint.y * closestPoint.y);

        SensorTrack t;
        t.ptr           = const_cast<Missile*>(&m);
        t.position      = m.getPosition();
        t.velocity      = m.getVelocity();
        t.distance      = dist;
        t.sinTheta      = sinTheta;
        t.closingSpeed  = -(relPos.x * relVel.x + relPos.y * relVel.y) / dist;
        t.timeToClosest = t_closest;
        t.closestDist   = closestDist;
        m_tracks.push_back(t);
    }
}

// ============================================================
// threatsByTTI — 按紧迫度排序
// ============================================================

const std::vector<SensorTrack*>& TrackStore::threatsByTTI() {
    // 复用成员缓冲：clear 不释放容量，避免每帧堆分配
    m_threatBuf.clear();
    for (auto& t : m_tracks) {
        m_threatBuf.push_back(&t);
    }
    std::sort(m_threatBuf.begin(), m_threatBuf.end(),
        [](const SensorTrack* a, const SensorTrack* b) {
            return a->timeToClosest < b->timeToClosest;
        });
    return m_threatBuf;
}

// ============================================================
// removeDead — 公开清理接口
// ============================================================

void TrackStore::removeDead() {
    m_tracks.remove_if([](const SensorTrack& t) {
        return !t.ptr || t.ptr->isDead();
    });
}
