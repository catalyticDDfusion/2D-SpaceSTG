#include "Warhead.h"
#include "core/Constants.h"                  // Const::PI
#include "../../armor/ArmorSystem.h"        // ArmorSystem (complete type)
#include "../../armor/NukeDamage.h"         // NukeDamage::ProcessNuke (射线式面积杀伤)
#include "../../../world/ScreenFlash.h"     // ScreenFlash (核爆白屏)
#include "../../../world/music.h"           // SoundEffectPlayer (核弹音效)
#include <cmath>

namespace {

// 核弹固定参数（未走配置序列化）。
constexpr float kNukeEtaKinetic    = 0.05f;
constexpr float kNukeBlastRadius_m = 2000.f;

// ── 核：音效 + 全屏白屏 + 面积杀伤 ──
void detonateNuclear(const WarheadDef& def, const DetonationContext& ctx) {
    SoundEffectPlayer::getInstance().play("nuke", 600.f, 1.f);

    // ★ 核爆白屏（全屏致盲）：这里是全项目唯一的核爆入口，所以触发点放这。
    //   峰值按【引爆瞬间】到玩家（观察点）的距离一次反比，0.5 s 内散尽。
    ScreenFlash::getInstance().trigger(ctx.position);

    // --- 收集范围内所有装甲 (平等遍历) ---
    //   距离基准 = 质心（装甲位姿枢轴是船体原点，两者相差 Body::m_comLocal）。
    std::vector<ArmorSystem*> inRange;
    for (auto* armor : ctx.armorTargets) {
        if (!armor) continue;
        const sf::Vector2f c = armor->GetCenterOfMassWorld();
        const float dx = ctx.position.x - c.x;
        const float dy = ctx.position.y - c.y;
        if (std::sqrt(dx * dx + dy * dy) < kNukeBlastRadius_m)
            inRange.push_back(armor);
    }
    if (inRange.empty()) return;

    NukeDamage::ProcessNuke(ctx.position, def.yield_J, def.plasmaMass_kg,
                            kNukeEtaKinetic, inRange);

    // ★ 导弹不在此单独结算：ArmorTargets::build 已把存活导弹的装甲并入 armorTargets
    //   （见 SolidImpact.cpp），上面这轮射线扇区已覆盖它们。
}

// ── 动能：弹体蜕皮成"等宽铁柱"，交给弹丸管线 ──
void detonateKinetic(const WarheadDef& def, const DetonationContext& ctx) {
    if (!ctx.projectiles || !def.material) return;

    // 战斗部只提供材料(密度)+质量；碰撞宽度 = 弹体宽(bodyWidth/2)，
    // 有效厚度由"当前总质量/(截面积·密度)"反推。
    const float radius = ctx.bodyWidth_m * 0.5f;
    if (radius <= 0.f || def.material->density <= 0.f) return;

    ProjectileSpec s;
    s.position  = ctx.position;
    s.velocity  = ctx.velocity;
    s.material  = def.material;
    s.radius_m  = radius;
    s.length_m  = ctx.bodyMass_kg / (Const::PI * radius * radius * def.material->density);
    s.angleDeg  = std::atan2(ctx.flightDir.y, ctx.flightDir.x) * 180.f / Const::PI;
    s.ownerType = ctx.ownerType;
    s.color     = sf::Color::White;
    s.ttl_s     = 0.5f;

    ctx.projectiles->spawn(s);
}

}  // namespace

void detonateWarhead(const WarheadDef& def, const DetonationContext& ctx) {
    switch (def.kind) {
    case WarheadDef::Kind::Nuclear: detonateNuclear(def, ctx); break;
    case WarheadDef::Kind::Kinetic: detonateKinetic(def, ctx); break;
    }
}
