#pragma once

// ============================================================
// ShipCapabilities — 飞船能力查询接口
// ============================================================
// 从 ShipConfig 自动生成。PlayerCmd/EnemyCmd 初始化时读取，
// 决定哪些按键有效、AI 采用什么策略。
// 纯数据，无方法，无依赖。
// ============================================================

enum class EngineType : int { None = 0, Chemical, Fusion, Ion };

struct ShipCapabilities {
    // ── 推进 ──
    bool  canThrust       = false;
    bool  canAfterburner  = false;
    EngineType engineType = EngineType::None;

    // ── 武器 ──
    bool canFireGun       = false;
    int  gunSlots         = 0;
    bool canLaunchMissile = false;
    int  missileSlots     = 0;
    bool canCIWS          = false;

    // ── 反舰导弹能力（从弹架弹种推导；供发射决策估"追不追得上"）──
    float missileDeltaV_mps = 0.f;   // 可用 Δv = Ve·ln(m0/mf)（相对母舰）
    float missileBurnTime_s = 0.f;   // 动力段时长 = 推进剂 / (推力/Ve)

    // ── 传感器 ──
    bool  canRadar       = false;
    bool  canTrackTarget = false;
    float radarRange_m   = 0.f;

    // ── 防御 ──
    bool canShield = false;
    bool hasArmor  = false;
    int  armorLayers = 0;

    // ── 机动 ──
    float maxTurnRate_dps = 0.f;
    float maxAccel_gees   = 0.f;

    // ── 电子战 ──
    bool canECM   = false;
    bool canDecoy = false;

    // ── 乘员 ──
    bool hasCrew = false;

    // ── 特殊 ──
    bool canRepair = false;
};
