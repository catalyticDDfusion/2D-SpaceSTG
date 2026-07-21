#pragma once
#include <SFML/System/Vector2.hpp>
#include <string>
#include <vector>

// ============================================================
// TelemetrySnapshot — UI 数据快照
// ============================================================
// 每帧由 ShipPlayer/ShipEnemy 的 snapshot() 方法填充。
// UI 层只读此结构，不依赖任何游戏实体。
// ============================================================

struct TelemetrySnapshot {
    // ── 推进剂 ──
    float propellant_kg    = 0.f;   // H2O / 单一推进剂当前量
    float maxPropellant_kg = 0.f;
    float fusionFuel_kg    = 0.f;   // 氘 / 聚变燃料当前量
    float maxFusionFuel_kg = 0.f;

    // ── 推力参数 ──
    float throttle       = 0.f;     // 0..1 (或 >1 表示过载)
    float afterburner    = 0.f;     // 0..1 水喷射比例
    float thrust_N       = 0.f;
    float exhaustVel_mps = 0.f;     // Ve
    float massFlow_kgs   = 0.f;     // 总质量流率

    // ── 运动 ──
    float accel_gees = 0.f;
    float speed_mps  = 0.f;
    sf::Vector2f position;
    sf::Vector2f velocity;

    // ── 反应堆 ──
    const char* reactorMode     = "OFF";
    float reactorTemp_keV       = 0.f;
    float reactorPressure_MPa   = 0.f;
    float fusionPower_MW        = 0.f;
    float waterFlow_kgs         = 0.f;
    bool  overloading           = false;

    // ── 弹药 ──
    int missileCount = 0;
    int bulletCount  = 0;
    float bulletSpeed_mps = 0.f;

    // ── 乘员 ──
    float crewHP    = 100.f;
    float maxCrewHP = 100.f;

    // ── 命令执行反馈 ──
    struct Feedback {
        std::string actionId;   // "MISSILE", "REACTOR", "GUN", "RADAR"
        std::string result;     // "LAUNCHED", "NO_AMMO", "NO_TARGET", "INVALID_SEQ"
    };
    std::vector<Feedback> lastFeedbacks;

    // ── 燃料低告警 ──
    bool fuelLow    = false;
    bool fusionLow  = false;

    // ── 未来扩展 ──
    const char* radarMode = "OFF";
    float thermalTemp_C   = 35.f;
    bool  thermalWarning  = false;
    bool  ecmActive       = false;
};
