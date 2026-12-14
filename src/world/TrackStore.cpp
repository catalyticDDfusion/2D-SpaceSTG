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
                          float phi, float dt) {
    m_tracks.remove_if([](const SensorTrack& t) {
        return !t.ptr || t.ptr->isDead() || t.ptr->isInterceptor();
    });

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
            t.aClosing      = 0.f;
            t.timeToClosest = 1e9f;
            t.closestDist   = 0.f;
            continue;
        }

        float cross   = std::abs(relPos.x * relVel.y - relPos.y * relVel.x);
        t.sinTheta    = cross / (dist * relSpeed);
        const float newClosing = -(relPos.x * relVel.x + relPos.y * relVel.y) / dist;
        t.aClosing    = (dt > 1e-6f) ? (newClosing - t.closingSpeed) / dt : 0.f;
        t.closingSpeed = newClosing;

        float dot     = relPos.x * relVel.x + relPos.y * relVel.y;
        float t_closest = -dot / relSpeed2;
        t.timeToClosest = (t_closest >= 0.f) ? t_closest : 1e9f;

        sf::Vector2f closestPoint = relPos + relVel * t.timeToClosest;
        t.closestDist = std::sqrt(closestPoint.x * closestPoint.x +
                                   closestPoint.y * closestPoint.y);
    }

    m_tracks.remove_if([](const SensorTrack& t) {
        return t.closingSpeed < 0.f;
    });

    // ★ 新增判定：先按"已在册的弹指针"建集合，再逐弹 O(1) 查。
    //   原来每枚弹都扫一遍 m_tracks（M×T 次链表跳），是全舰火控里最贵的一项。
    //   集合只在本函数内有效：插入/删除都发生在本次 refresh 的 add 循环之前。
    m_tracked.clear();
    m_tracked.reserve(m_tracks.size() * 2);
    for (const auto& t : m_tracks) m_tracked.insert(t.ptr);

    for (const auto& m : allMissiles) {
        if (m.isDead()) continue;
        if (m.ownerType == selfOwnerType) continue;
        if (m.isInterceptor()) continue;  // 拦截弹不进入威胁筛查（只撞自己的 m_target）

        if (m_tracked.count(&m)) continue;

        sf::Vector2f relPos = m.getPosition() - hostPos;
        sf::Vector2f relVel = m.getVelocity() - hostVel;
        float dist2  = relPos.x * relPos.x + relPos.y * relPos.y;
        float dist   = std::sqrt(dist2);
        float relSpeed2 = relVel.x * relVel.x + relVel.y * relVel.y;
        float relSpeed  = std::sqrt(relSpeed2);

        if (relSpeed < 100.f) continue;
        if (dist < 0.001f) continue;

        float cross    = std::abs(relPos.x * relVel.y - relPos.y * relVel.x);
        float sinTheta = cross / (dist * relSpeed);
        if (sinTheta > phi) continue;

        float dot       = relPos.x * relVel.x + relPos.y * relVel.y;
        float t_closest = -dot / relSpeed2;
        if (t_closest < 0.f) continue;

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


const std::vector<SensorTrack*>& TrackStore::threatsByTTI() {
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


void TrackStore::removeDead() {
    m_tracks.remove_if([](const SensorTrack& t) {
        return !t.ptr || t.ptr->isDead();
    });
}
