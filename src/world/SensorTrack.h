#pragma once

class Missile;

// ============================================================
// SensorTrack — 一条来袭导弹航迹
// ============================================================

struct SensorTrack {
    Missile*     ptr = nullptr;       // 每帧验证 isDead()，死亡时移除

    float closingSpeed  = 0.f;        // 接近速率 (m/s)
    float aClosing      = 0.f;        // 连线方向速度变化率 (m/s²)，正 = 越收越快
    float sinTheta      = 0.f;        // sin(relPos, relVel 夹角)
    float timeToClosest = 1e9f;       // 抵达最近点的时间 (s)

    // ── 本舰火控【本帧】的处置结论（渲染只读，出口见 FireControl::trackFor）──
    // ★ 每帧由 assignCIWS 先清零再写，故 render 读到的必是本帧值。
    bool ciwsCandidate = false;       // 通过近防炮门限 → 在近防炮威胁名单里
    bool ciwsTarget    = false;       // 本舰近防炮当前的分配目标（= 候选里的头名）
};
