#include "TrackStore.h"
#include "../entities/Missile.h"
#include <cmath>
#include <algorithm>

// ============================================================
// refresh — 从全局导弹列表全量刷新
// ============================================================

void TrackStore::refresh(const std::list<Missile>& allMissiles,
                          int selfOwnerType,
                          sf::Vector2f hostPos, sf::Vector2f hostVel) {
    m_selfOwnerType = selfOwnerType;

    // ★ 每帧全量重建 — 避免上一帧已销毁导弹的悬空指针
    m_tracks.clear();

    for (const auto& m : allMissiles) {
        if (m.isDead()) continue;
        if (m.ownerType == selfOwnerType) continue;

        sf::Vector2f relPos = m.getPosition() - hostPos;
        sf::Vector2f relVel = m.getVelocity() - hostVel;
        float dist2 = relPos.x * relPos.x + relPos.y * relPos.y;
        if (dist2 < 0.001f) continue;
        float dist = std::sqrt(dist2);

        float dot = relPos.x * relVel.x + relPos.y * relVel.y;
        if (dot >= 0.f) continue;

        float relSpeed = std::sqrt(relVel.x * relVel.x + relVel.y * relVel.y);
        if (relSpeed < 0.001f) continue;

        float closingSpeed = -dot / dist;
        float tti = dist / closingSpeed;

        SensorTrack t;
        t.entityId     = 0;
        t.ptr          = const_cast<Missile*>(&m);
        t.position     = m.getPosition();
        t.velocity     = m.getVelocity();
        t.distance     = dist;
        t.closingSpeed = closingSpeed;
        t.timeToImpact = tti;
        m_tracks.push_back(t);
    }
}

// ============================================================
// threatsByTTI — 按紧迫度排序
// ============================================================

std::vector<SensorTrack*> TrackStore::threatsByTTI() {
    std::vector<SensorTrack*> result;
    for (auto& t : m_tracks) {
        result.push_back(&t);
    }
    std::sort(result.begin(), result.end(),
        [](const SensorTrack* a, const SensorTrack* b) {
            return a->timeToImpact < b->timeToImpact;
        });
    return result;
}

// ============================================================
// 查找
// ============================================================

SensorTrack* TrackStore::find(EntityId id) {
    for (auto& t : m_tracks) {
        if (t.entityId == id) return &t;
    }
    return nullptr;
}

// ============================================================
// 拦截标记
// ============================================================

void TrackStore::markCIWS(EntityId id) {
    for (auto& t : m_tracks) {
        if (t.entityId == id || t.ptr == reinterpret_cast<Missile*>(static_cast<uintptr_t>(id))) {
            t.assignedCIWS++;
            return;
        }
    }
    // fallback: mark first unassigned track
    for (auto& t : m_tracks) {
        if (t.assignedCIWS == 0) {
            t.assignedCIWS++;
            return;
        }
    }
}

void TrackStore::markKinetic(EntityId id, int count) {
    for (auto& t : m_tracks) {
        if (t.entityId == id || t.ptr == reinterpret_cast<Missile*>(static_cast<uintptr_t>(id))) {
            t.assignedKinetic += count;
            return;
        }
    }
}

// purgeDead 已移除 — refresh() 每帧全量重建，无需单独清理
