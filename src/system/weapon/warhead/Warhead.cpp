#include "Warhead.h"
#include "core/Constants.h"                  // Const::PI
#include "../../armor/ArmorSystem.h"        // ArmorSystem (complete type)
#include "../../armor/NukeDamage.h"         // NukeDamage::ProcessNuke (射线式面积杀伤)
#include "../../../world/ScreenFlash.h"     // ScreenFlash (核爆白屏)
#include "../../../world/music.h"           // SoundEffectPlayer (核弹音效)
#include <cmath>
#include <random>
#include <algorithm>

namespace {

// 核弹固定参数（未走配置序列化）。
constexpr float kNukeEtaKinetic    = 0.05f;
// 杀伤截断 = 能量通量阈值 (J/m²)：爆心处通量 E_thermal/(4πr²) 低于它 → 该目标不收。
// （替代原 2000 m 固定半径：改由当量现算，默认 10 kt 时约 17.8 km。）
constexpr float kNukeMinFluence_Jpm2 = 10.f * 1000.f;

// ── 核：音效 + 全屏白屏 + 面积杀伤 ──
void detonateNuclear(const WarheadDef& def, const DetonationContext& ctx) {
    SoundEffectPlayer::getInstance().play("nuke", 600.f, 1.f);

    // ★ 核爆白屏（全屏致盲）：这里是全项目唯一的核爆入口，所以触发点放这。
    //   峰值按【引爆瞬间】到玩家（观察点）的距离一次反比，0.5 s 内散尽。
    ScreenFlash::getInstance().trigger(ctx.position);

    // --- 收集所有装甲 (平等遍历；通量低于阈值则不收) ---
    //   距离基准 = 质心（装甲位姿枢轴是船体原点，两者相差 Body::m_comLocal）。
    //   通量判据 E/(4πd²) ≥ F_min  ⇔  d² ≤ E/(4πF_min)：先折成平方距离，免开方。
    const float E_thermal = def.yield_J * (1.f - kNukeEtaKinetic);
    const float d2Max     = E_thermal / (4.f * Const::PI * kNukeMinFluence_Jpm2);
    std::vector<ArmorSystem*> inRange;
    for (auto* armor : ctx.armorTargets) {
        if (!armor) continue;
        const sf::Vector2f c = armor->GetCenterOfMassWorld();
        const float dx = ctx.position.x - c.x;
        const float dy = ctx.position.y - c.y;
        if (dx * dx + dy * dy <= d2Max)
            inRange.push_back(armor);
    }
    if (inRange.empty()) return;

    NukeDamage::ProcessNuke(ctx.position, def.yield_J, def.mass_kg,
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
    s.ownerType = ctx.ownerType;
    s.color     = sf::Color::White;
    s.ttl_s     = 0.5f;

    ctx.projectiles->spawn(s);
}

// ── 破片：撒 N 枚等宽高圆柱片（弹体自身质量/几何不参与，只借弹体速度）──
//   炸药的化学能部分暂忽略：均速/速度σ/扩散角σ 都是直接参数。
void detonateFragmentation(const WarheadDef& def, const DetonationContext& ctx) {
    if (!ctx.projectiles || !def.material) return;
    if (def.fragmentCount <= 0 || def.mass_kg <= 0.f) return;

    // 单片质量 = 弹头质量 / 片数；等宽高圆柱（与所有投射物同一约定：直径 = 长度）：
    //   m = ρ·π·r²·L, L = 2r  ⇒  r = ∛(m / (2πρ))
    const float fragMass = def.mass_kg / static_cast<float>(def.fragmentCount);
    const float r = std::cbrt(fragMass / (2.f * Const::PI * def.material->density));
    if (r <= 0.f) return;

    // 随机源：本文件自带单一引擎，无需从 props 穿参进来。
    // 进程内持续消耗 ⇒ 每次引爆图案都不同；固定种子 ⇒ 跨进程可复现。
    static std::mt19937 rng;
    std::normal_distribution<float> speedDist(def.fragmentSpeed_mps, def.fragmentSpeedSigma_mps);
    std::normal_distribution<float> angleDist(0.f, def.fragmentSpreadSigma_deg);

    const float baseDeg = std::atan2(ctx.flightDir.y, ctx.flightDir.x) * 180.f / Const::PI;
    const float limit   = def.fragmentSpreadSigma_deg * 3.f;   // 角度截断到 ±3σ

    for (int i = 0; i < def.fragmentCount; ++i) {
        const float ang = (baseDeg + std::clamp(angleDist(rng), -limit, limit)) * Const::PI / 180.f;
        const sf::Vector2f dir(std::cos(ang), std::sin(ang));
        const sf::Vector2f vel = dir * std::max(speedDist(rng), 0.f) + ctx.velocity;

        ProjectileSpec s;
        s.position  = ctx.position;
        s.velocity  = vel;
        s.material  = def.material;
        s.radius_m  = r;
        s.length_m  = 2.f * r;   // 等宽高
        s.ownerType = ctx.ownerType;
        s.color     = sf::Color::Yellow;
        s.ttl_s     = 2.f;

        ctx.projectiles->spawn(s);
    }
}

}  // namespace

void detonateWarhead(const WarheadDef& def, const DetonationContext& ctx) {
    switch (def.kind) {
    case WarheadDef::Kind::Nuclear:       detonateNuclear(def, ctx); break;
    case WarheadDef::Kind::Kinetic:       detonateKinetic(def, ctx); break;
    case WarheadDef::Kind::Fragmentation: detonateFragmentation(def, ctx); break;
    }
}
