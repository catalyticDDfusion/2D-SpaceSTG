#pragma once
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
    float aClosing      = 0.f;        // 连线方向速度变化率 (m/s²)，正 = 越收越快
    float sinTheta      = 0.f;        // sin(relPos, relVel 夹角)
    float timeToClosest = 1e9f;       // 抵达最近点的时间 (s)
    float closestDist   = 1e9f;       // 最近点距离 (m)

    // 火控本帧分配结论（渲染只读）
    bool horizontalAssigned = false;  // 有活水平批次
    bool railAssigned       = false;  // 有活斜发批次

    // ── 本舰火控【本帧】的处置结论（渲染只读，出口见 FireControl::trackFor）──
    // ★ 语义是「本舰怎么看它」，属观察方、不属弹 —— 故随航迹走，不随弹走。
    // ★ 每帧由 assignCIWS 先清零再写，故 render 读到的必是本帧值。
    bool ciwsCandidate = false;       // 通过近防炮门限 → 在近防炮威胁名单里
    bool ciwsTarget    = false;       // 本舰近防炮当前的分配目标（= 候选里的头名）
};
