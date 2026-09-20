#pragma once
#include "Material.h"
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
    sf::Color color      = sf::Color::Green;
    int   ammoPerShot    = 1;        // 每次开火消耗几发
    float tracerWidth    = 8.f;      // ★ 当前无效：Bullet 构造内按弹丸半径重算覆盖（口径待定）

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
