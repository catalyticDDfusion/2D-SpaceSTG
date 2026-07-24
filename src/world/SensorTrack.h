#pragma once
#include "EntityId.h"
#include <SFML/System/Vector2.hpp>

class Missile;

// ============================================================
// SensorTrack — 一条来袭导弹航迹
// ============================================================
// 使用 theta-angle 判定威胁（sinTheta < phi），按抵达最近点时间排序。
// TrackStore 以 Missile* 为 key 增量维护，只清理死亡导弹。
// ============================================================

struct SensorTrack {
    Missile*     ptr = nullptr;       // 每帧验证 isDead()，死亡时移除

    sf::Vector2f position;
    sf::Vector2f velocity;

    float distance      = 0.f;        // 当前到本舰距离 (m)
    float closingSpeed  = 0.f;        // 接近速率 (m/s)
    float sinTheta      = 0.f;        // sin(relPos, relVel 夹角)
    float timeToClosest = 1e9f;       // 抵达最近点的时间 (s)
    float closestDist   = 1e9f;       // 最近点距离 (m)
};
