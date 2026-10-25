#pragma once
#include "Material.h"
#include "WarheadDef.h"
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>
#include <cstdint>
#include <vector>

class Body;

// ============================================================
// 引信模式
// ============================================================
enum class FuzeMode : uint8_t {
    Proximity = 0,  // 近炸
    Contact   = 1,  // 碰炸
};

// ============================================================
// Mission — 任务（弹的"使用建议"标签 / 指令层的"需求"）
// ============================================================
// ★ 两层含义刻意同名：
//   • 弹种上——"我能干这个 + 有多适配"（MissileRole：静态建议，不产生决策）
//   • LaunchCommand 上——"这一发去干什么"（发射时的意图，由船决定）
//   选弹 = 指令给 Mission → 在声明了该 Mission 的弹里按 priority 取。
//   未声明该 Mission 的弹【不可选】（硬过滤）——"拦截不用核弹"靠的是核弹文件里
//   没写 AntiMissile，而不是某处一条 if。这样新增武器种类不需要动 AI / 火控。
enum class Mission : uint8_t {
    AntiShip    = 0,  // 反舰
    AntiMissile = 1,  // 拦截来袭导弹
};

// ── 弹种的"我能干什么"条目 ──
// priority ≥ 1，越大越优先。刻度只在同一 Mission 内比较，不同 Mission 互不相干
// （同一枚弹可以在反舰里排最后、在拦截里排第一）。
struct MissileRole {
    Mission mission;
    int     priority = 1;
};

// 碰炸距离 (m)：全弹统一写死（引信模式与它无关 —— 两种弹头都走这条判定）。
// 语义 = 命中判定的提前量；对核弹头它同时是爆心沿飞行方向的后退距离（见 SolidImpact）。
inline constexpr float kMissileContactStandoff = 10.f;

// ============================================================
// LaunchCommand — 发射时的战术指令（船 → 弹）
// ============================================================
// ★ 只表达"打什么任务"，不携带弹体表现参数 ——
//   导引率/引信/近炸距离是弹的自我描述（MissileAmmoType），发射时由弹自己读。
//   船行使决策的方式是"选哪一枚"，不是"改这一枚"。
struct LaunchCommand {
    Body*        target    = nullptr;
    Mission      mission   = Mission::AntiShip;  // ★ 这一发的任务（选弹依据 + 弹内行为依据）
    int          batchId   = -1;     // 所属 FireBatch ID（-1 = 不属于批次）
    sf::Vector2f             aimPoint;   // 静态飞行方向点
    const sf::Vector2f*      aimSource = nullptr;  // ★ 动态指向源（驾束制导）
    const char*  missileId = nullptr;   // ★ 点名要发射的弹种 id（nullptr = 按 mission 自动挑）
    unsigned long long targetId  = 0;   // ★ 目标稳定 ID（防队列/批次持有悬空指针；放末尾不破坏聚合初始化顺序）
};

// ============================================================
// MissileAmmoType — 导弹弹种定义（唯一弹种结构）
// ============================================================
// ★ 弹头按【名字】引用硬编码表（Warheads）：参数不在文件里，仅一个名字。
//   发射时由弹自己取表项（见 Missile 构造），船不覆盖。
// ============================================================
struct MissileAmmoType {
    const char* id          = "hv_ar";  // ★ 全局唯一导弹类型 id（独立文件 data/missiles/*.txt）
    const char* name        = "HVAR";

    float dryMass_kg          = 10.f;
    float propellantMass_kg   = 20.f;
    float thrust_N            = 10000.f;
    float exhaustVelocity_mps = 5000.f;

    const char* warheadId = nullptr;
    const WarheadDef* warhead() const { return Warheads::byName(warheadId); }

    // ---- 使用建议：我能干什么 + 有多适配（选弹依据；决策权在船，见 LaunchCommand::mission）----
    // ★ 不声明某 Mission = 该任务选不到这枚弹（硬过滤，见 ShipHardware::pickSlot）。
    std::vector<MissileRole> roles;

    float    navGain  = 2.f;                 // 导引率（PN 增益；0 = 纯追踪）
    float    rcsAngAccel_dps2 = 0.f;         // ★ 定义文件必填（rcsAngAccel）；此 0 仅为临时/未绑定对象占位
    float    sideThrust_N = -1.f;            // 侧推推力 (N)；-1 = 无侧推（走普通 nagv 逻辑）
    FuzeMode fuze     = FuzeMode::Contact;   // 引信模式：只有 Proximity 才近炸
    float    proxDist = 200.f;               // 近炸距离 (m)（仅 fuze==Proximity 生效）

    bool hasRole(Mission m) const { return priorityOf(m) > 0; }
    int  priorityOf(Mission m) const {
        for (const auto& r : roles) if (r.mission == m) return r.priority;
        return 0;   // 0 = 未声明 = 不可选（约定 priority ≥ 1）
    }

    const Material* bodyScheme    = &Materials::ALUMINUM;
    float              bodyThickness = 0.005f;  // 5mm 铝壳
    float              bodyLength    = 2.0f;    // 弹长 (m)
    float              bodyWidth     = 0.2f;    // 弹宽 (m)

    int        ammoPerShot = 1;
    sf::Color  color       = sf::Color::Yellow;
};
