#pragma once

// ============================================================
// ShipCapabilities — 飞船能力查询接口
// ============================================================

struct ShipCapabilities {
    bool  canThrust       = false;
    bool  canAfterburner  = false;

    bool canFireGun       = false;
    bool canLaunchMissile = false;

    float missileDeltaV_mps = 0.f;   // 可用 Δv = Ve·ln(m0/mf)（相对母舰）
    float missileBurnTime_s = 0.f;   // 动力段时长 = 推进剂 / (推力/Ve)
};
