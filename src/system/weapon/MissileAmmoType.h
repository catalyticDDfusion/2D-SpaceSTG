#pragma once
#include "../armor/ArmorMaterial.h"
#include <SFML/Graphics/Color.hpp>
#include <cstdint>

class Warhead;
class Body;

// ============================================================
// 制导模式
// ============================================================
enum class GuidanceMode : uint8_t {
    PP = 0,         // 纯追逐
    PN = 1,         // 比例导引
    ImprovedPN = 2, // 改进PN (拦截航线)
};

// ============================================================
// 引信模式
// ============================================================
enum class FuzeMode : uint8_t {
    Proximity = 0,  // 近炸
    Contact   = 1,  // 碰炸
};

// ============================================================
// LaunchCommand — 发射时的战术指令
// ============================================================
struct LaunchCommand {
    Body*        target          = nullptr;
    GuidanceMode guidance        = GuidanceMode::ImprovedPN;
    float        navGain         = 5.f;
    FuzeMode     fuze            = FuzeMode::Proximity;
    float        proxDist        = 200.f;
    float        contactStandoff = 10.f;
    bool         isInterceptor   = false;  // ★ 拦截弹标记（碰撞判定+飞越自毁）
    int          batchId         = -1;     // 所属 FireBatch ID（-1 = 不属于批次）
    sf::Vector2f             aimPoint;   // 静态飞行方向点
    const sf::Vector2f*      aimSource = nullptr;  // ★ 动态指向源（驾束制导）
    unsigned long long targetId  = 0;   // ★ 目标稳定 ID（防队列/批次持有悬空指针；放末尾不破坏聚合初始化顺序）
};

// ============================================================
// MissileAmmoType — 导弹弹种定义
// ============================================================
struct MissileAmmoType {
    const char* name          = "HVAR";

    // ---- 弹体 ----
    float dryMass_kg          = 10.f;
    float propellantMass_kg   = 20.f;
    float thrust_N            = 10000.f;
    float exhaustVelocity_mps = 5000.f;

    // ---- 战斗部 ----
    const Warhead* warhead    = nullptr;

    // ---- 默认发射指令 ----
    GuidanceMode defaultGuidance   = GuidanceMode::ImprovedPN;
    float        defaultNavGain    = 5.f;
    FuzeMode     defaultFuze       = FuzeMode::Proximity;
    float        defaultProxDist   = 200.f;
    float        defaultStandoff   = 10.f;

    // ---- 弹体装甲 (等腰三角形甲片) ----
    const ArmorScheme* bodyScheme    = &ArmorSchemes::ALUMINUM;
    float              bodyThickness = 0.005f;  // 5mm 铝壳
    float              bodyLength    = 2.0f;    // 弹长 (m)
    float              bodyWidth     = 0.2f;    // 弹宽 (m)

    // ---- 弹药库 ----
    int        ammoPerShot = 1;
    sf::Color  color       = sf::Color::Yellow;
};
