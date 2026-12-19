#pragma once
#include "Material.h"
#include "WarheadDef.h"             // WarheadDef / Warheads（弹头按名字引用）
#include "core/Constants.h"        // Const::PI
#include <SFML/Graphics/Color.hpp>

// ============================================================
// AmmoType — 弹种定义 (纯数据, header-only)
// ============================================================
// 投射物 = 材料 + 半径 + 长度。质量自动推导。
struct AmmoType {
    const char* name     = "AP";

    const Material* projMaterial = &Materials::STEEL;
    float projRadius_m  = 0.04f;     // 半径 4cm = Ø8cm
    float projLength_m  = 0.0255f;   // 长度 (m)

    float bulletSpeed    = 20000.f;   // 初速 (m/s)
    // 出膛散布：两路独立正态速度误差的 1σ，无截断；数值为对应速度 1σ / bulletSpeed。
    // spreadPerp 即垂直速度的 1σ；小角近似下等于弹道偏角 1σ（rad）。0 = 无散布。
    float spreadParallel = 0.f;   // 沿瞄准方向的速度误差比例
    float spreadPerp     = 0.f;   // 垂直瞄准方向的速度误差比例（等价于 1σ 角，rad）
    sf::Color color      = sf::Color::Green;
    int   ammoPerShot    = 1;        // 每次开火消耗几发
    float tracerWidth    = 8.f;      // ★ 当前无效：Bullet 构造内按弹丸半径重算覆盖（口径待定）

    // ── 弹头（可选）：只存【名字】，参数在硬编码表 Warheads 里；nullptr = 无弹头（纯穿甲弹）──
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
