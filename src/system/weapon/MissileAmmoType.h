#pragma once
#include "../armor/Material.h"
#include "warhead/WarheadDef.h"
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>
#include <cstdint>

class Warhead;
class Body;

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
    float        navGain         = 0.5f;
    FuzeMode     fuze            = FuzeMode::Proximity;
    float        proxDist        = 200.f;
    float        contactStandoff = 10.f;
    bool         isInterceptor   = false;  // ★ 拦截弹标记（碰撞判定+飞越自毁）
    int          batchId         = -1;     // 所属 FireBatch ID（-1 = 不属于批次）
    sf::Vector2f             aimPoint;   // 静态飞行方向点
    const sf::Vector2f*      aimSource = nullptr;  // ★ 动态指向源（驾束制导）
    const char*  missileId   = nullptr;   // ★ 要发射的弹种 id（nullptr = 发射时挑第一个可发射槽）
    unsigned long long targetId  = 0;   // ★ 目标稳定 ID（防队列/批次持有悬空指针；放末尾不破坏聚合初始化顺序）
};

// ============================================================
// MissileAmmoType — 导弹弹种定义（唯一弹种结构）
// ============================================================
// 弹种 + 战斗部定义"放一起"：warheadDef 是配置层（序列化/编辑器用），
// warhead 是装配器注入的运行时实例（ShipHardware::makeWarhead）。
// 取代旧的 MissileAmmoDef/MissileAmmoType 双份平行结构。
// ============================================================
struct MissileAmmoType {
    const char* id          = "hv_ar";  // ★ 全局唯一导弹类型 id（独立文件 data/missiles/*.txt）
    const char* name        = "HVAR";

    // ---- 弹体 ----
    float dryMass_kg          = 10.f;
    float propellantMass_kg   = 20.f;
    float thrust_N            = 10000.f;
    float exhaustVelocity_mps = 5000.f;

    // ---- 战斗部 ----
    WarheadDef     warheadDef;            // 配置定义（内嵌）
    const Warhead* warhead     = nullptr; // 运行时实例（装配器注入）

    // ---- 默认发射指令（引信/炸距随弹种走；导引率 navGain 在舰船弹架槽定义，动态可调）----
    FuzeMode     defaultFuze       = FuzeMode::Proximity;
    float        defaultProxDist   = 200.f;
    float        defaultStandoff   = 10.f;

    // ---- 弹体装甲 (等腰三角形甲片) ----
    const Material* bodyScheme    = &Materials::ALUMINUM;
    float              bodyThickness = 0.005f;  // 5mm 铝壳
    float              bodyLength    = 2.0f;    // 弹长 (m)
    float              bodyWidth     = 0.2f;    // 弹宽 (m)

    // ---- 弹药库 ----
    int        ammoPerShot = 1;
    sf::Color  color       = sf::Color::Yellow;
};
