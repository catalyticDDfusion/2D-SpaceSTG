#pragma once
#include "EntityId.h"
#include <SFML/System/Vector2.hpp>

class Missile;

// ============================================================
// SensorTrack — 一条来袭导弹航迹
// ============================================================
// 只记录对我方有威胁的导弹（dot(relPos, relVel) < 0 = 正在接近）。
// 由 TrackStore 维护，存储在 std::list 中（频繁增删不失效迭代器）。
// ============================================================

struct SensorTrack {
    EntityId     entityId;
    Missile*     ptr = nullptr;       // 每帧验证 isDead()

    sf::Vector2f position;
    sf::Vector2f velocity;

    float distance      = 0.f;        // 到本舰距离 (m)
    float closingSpeed  = 0.f;        // 接近速率 (m/s, 正值=靠近)
    float timeToImpact  = 1e9f;       // 预计碰撞时间 (s)

    // 拦截分配计数（防止过杀伤）
    int assignedCIWS     = 0;         // CIWS 已分配
    int assignedKinetic  = 0;         // 动能拦截器已分配
};
