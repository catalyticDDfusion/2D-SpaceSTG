#pragma once
#include "Material.h"
#include "WarheadDef.h"             // WarheadDef / Warheads（弹头按名字引用）
#include "core/Constants.h"        // Const::PI
#include <SFML/Graphics/Color.hpp>
#include <vector>

// ============================================================
// AmmoType — 弹种定义 (纯数据, header-only)
// ============================================================
// 投射物 = 材料 + 半径 + 长度。质量自动推导。
struct AmmoType {
    const char* name     = "AP";

    // ── 投射物几何 ──
    const Material* projMaterial = &Materials::STEEL;
    float projRadius_m  = 0.04f;     // 半径 4cm = Ø8cm
    float projLength_m  = 0.0255f;   // 长度 (m); 默认值由目标质量反推而来

    float bulletSpeed    = 20000.f;   // 初速 (m/s)
    // 出膛散布（炮管负责）：两条独立正态误差的 1σ，无量纲比例 = 实际 1σ / bulletSpeed。
    // spreadParallel 沿炮管指向，spreadPerp 垂直于它（散布锥半角 ≈ spreadPerp）。0 = 精准。
    float spreadParallel = 0.f;
    float spreadPerp     = 0.f;
    sf::Color color      = sf::Color::Green;
    int   ammoPerShot    = 1;        // 每次开火消耗几发
    float tracerWidth    = 8.f;      // ★ 当前无效：Bullet 构造内按弹丸半径重算覆盖（口径待定）

    // ── 弹头（可选）：只存【名字】，参数在硬编码表 Warheads 里；nullptr = 无弹头（纯穿甲弹）──
    // ★ 炸高不在弹种上 —— 它是弹头的推荐值，发射时经 Gun::tryFire 装订进弹丸。
    const char* warheadId = nullptr;
    const WarheadDef* warhead() const { return Warheads::byName(warheadId); }

    // 推导: 质量 = ρ·π·r²·L（唯一实现 = Material.h::CylinderMassKg）
    float GetMass() const {
        return CylinderMassKg(projMaterial->density, projRadius_m, projLength_m);
    }
};

// ============================================================
// AmmoSlot — 弹药槽描述 (弹种 + 容量)
// ============================================================
struct AmmoSlot {
    AmmoType ammo;
    int      capacity = 10000;
};
