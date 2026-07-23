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
    sf::Vector2f             aimPoint;   // 静态飞行方向点
    const sf::Vector2f*      aimSource = nullptr;  // ★ 动态指向源（驾束制导）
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

    // ---- 弹体装甲 (3片三角形甲片) ----
    const ArmorScheme* bodyScheme    = &ArmorSchemes::ALUMINUM;
    float              bodyThickness = 0.005f;  // 5mm 铝壳

    // ---- 弹药库 ----
    int        ammoPerShot = 1;
    sf::Color  color       = sf::Color::Yellow;
};
