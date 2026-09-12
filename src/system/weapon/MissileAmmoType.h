#pragma once
#include "../armor/Material.h"
#include "warhead/WarheadDef.h"
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>
#include <cstdint>

class Body;

// ============================================================
// 引信模式
// ============================================================
enum class FuzeMode : uint8_t {
    Proximity = 0,  // 近炸
    Contact   = 1,  // 碰炸
};

// ============================================================
// MissileTuning — 导弹调参（导引率 / 引信模式 / 近炸距离）
// ============================================================
// ★ 唯一来源是 ShipCommand（由各舰 cmd 层硬编码下发）—— 弹种定义与弹架槽位都不再持有。
// ★ 哪几项真正生效由弹头类型自行决定，无需额外标志位：
//     动能弹头 → 只吃 navGain（近炸被 Missile::resolveProximityFuse 的 isKinetic 早退挡掉）
//     核弹头   → navGain + fuze + proxDist 三项全吃
//   因此"动能 ASM 忽略引信/近炸"不是特例分支，而是弹头类型天然的选择结果。
struct MissileTuning {
    float    navGain  = 2.f;                 // 导引率（PN 增益；0 = 纯追踪）
    FuzeMode fuze     = FuzeMode::Contact;   // 引信模式（近炸/碰炸）
    float    proxDist = 200.f;               // 近炸距离 (m)（仅 fuze==Proximity 且非动能弹头生效）
};

// 碰炸距离 (m)：全弹统一写死，不进调参通道（引信模式与它无关 —— 两种弹头都走这条判定）。
// 语义 = 命中判定的提前量；对核弹头它同时是爆心沿飞行方向的后退距离（见 SolidImpact）。
inline constexpr float kMissileContactStandoff = 10.f;

// ============================================================
// LaunchCommand — 发射时的战术指令
// ============================================================
// ★ 调参三项由 ShipCommand::MissileTuning 填（下单时快照，挂载后冻结）。
//   本结构的字段默认值仅为兜底：驾束核弹（无实体目标、空格引爆）不参与调参，
//   其三项在该路径上无任何读取点（无目标 → 不制导、不能近炸、不进碰撞判定）。
struct LaunchCommand {
    Body*        target          = nullptr;
    float        navGain         = 2.f;
    FuzeMode     fuze            = FuzeMode::Proximity;
    float        proxDist        = 200.f;
    float        contactStandoff = kMissileContactStandoff;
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
// 也是运行时唯一真源——导弹发射时据此自造一份自己的战斗部实例
// （不再由装配器注入跨容器指针，见 Missile 构造）。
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

    // ---- 战斗部定义（内嵌；导弹据此自造运行时实例）----
    WarheadDef     warheadDef;

    // 调参（导引率/引信/近炸距离）不在此定义 —— 唯一来源是 ShipCommand::MissileTuning。

    // ---- 弹体装甲 (等腰三角形甲片) ----
    const Material* bodyScheme    = &Materials::ALUMINUM;
    float              bodyThickness = 0.005f;  // 5mm 铝壳
    float              bodyLength    = 2.0f;    // 弹长 (m)
    float              bodyWidth     = 0.2f;    // 弹宽 (m)

    // ---- 弹药库 ----
    int        ammoPerShot = 1;
    sf::Color  color       = sf::Color::Yellow;
};
