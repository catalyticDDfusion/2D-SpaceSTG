#pragma once
#include "../../../contract/WarheadDef.h"   // WarheadDef / Warheads（硬编码弹头表）
#include <SFML/System/Vector2.hpp>
#include <SFML/Graphics/Color.hpp>
#include <vector>

class ArmorSystem;

// ============================================================
// ProjectileSpec — 战斗部要生成的一枚弹射物（纯数据）
// ============================================================
struct ProjectileSpec {
    sf::Vector2f    position;
    sf::Vector2f    velocity;
    const Material* material = nullptr;
    float           radius_m = 0.f;
    float           length_m = 0.f;
    int             ownerType = 0;
    sf::Color       color = sf::Color::White;
    float           ttl_s = 0.5f;
};

// ============================================================
// IProjectileSink — 弹丸输出端口（世界侧实现，见 solidImpact::BulletSink）
// ============================================================
class IProjectileSink {
public:
    virtual ~IProjectileSink() = default;
    virtual void spawn(const ProjectileSpec& spec) = 0;
};

// ============================================================
// DetonationContext — 引爆/命中时战斗部可用的全部输入
// ============================================================
// ★ 单一入参是刻意的：拆成"点效应/弹丸类"两个结构的话，调用方就得先判断自己哪一类，
//   那正是要消灭的分支（旧 isKinetic()）。用不到的字段是栈上 struct，零成本。
struct DetonationContext {
    // ── 事件（两类都可能用）──
    sf::Vector2f position;      // 爆心 / 命中点
    sf::Vector2f velocity;      // 弹体速度 → 弹丸初速
    sf::Vector2f flightDir;     // 碰炸法向 → 弹柱朝向（近炸/空爆时 = velocity 归一）
    int          ownerType = 0; // 0=player, 1=enemy

    // ── 弹体几何（"把弹体蜕皮成弹丸"的战斗部用）──
    float bodyWidth_m = 0.f;    // → 弹柱直径
    float bodyMass_kg = 0.f;    // → 弹柱长度 = 质量 /(πr²·ρ)

    // ── 面积杀伤目标（核）──
    const std::vector<ArmorSystem*>& armorTargets;

    // ── 弹丸输出端口（动能 / 未来破片）；点效应战斗部不读，可为 nullptr ──
    IProjectileSink* projectiles = nullptr;
};

// ============================================================
// detonateWarhead — 弹头效果的唯一入口
// ============================================================
// 碰炸 / 近炸 / 手动空爆 三种触发都只调这一句。"做什么"由 def.kind 决定：
//   Nuclear → 音效 + 核爆白屏 + 面积杀伤
//   Kinetic → 把弹体蜕皮成等宽钢柱，交给 ctx.projectiles
// ★ 弹头没有实例/虚函数/子类：表项（WarheadDef）就是全部数据。
// ★ 不变量：本函数不得读引信字段（burstHeight_m）—— 炸高由发射方装订进载具。
void detonateWarhead(const WarheadDef& def, const DetonationContext& ctx);
