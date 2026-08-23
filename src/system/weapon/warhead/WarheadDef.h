#pragma once
#include "../../armor/Material.h"   // Material, Materials

// ============================================================
// WarheadDef — 战斗部定义（配置层纯数据）
// ============================================================
// 装配器（ShipHardware::makeWarhead）在装配时实例化为 Warhead 对象。
// 位于独立头文件：MissileAmmoType 内嵌它（弹种 + 战斗部放一起），
// 同时被 ShipConfigIO（序列化）与编辑器（属性面板）消费。
// ============================================================
struct WarheadDef {
    enum class Kind { Kinetic, Nuclear };
    Kind kind = Kind::Kinetic;

    // Kinetic（→ KineticWarhead: 材料+固定质量。战斗部只有质量，无几何。
    //   碰撞宽度=弹体宽 bodyWidth, 有效厚度由"当前总质量/(截面积·密度)"反推）
    const Material* material = &Materials::STEEL;
    float mass_kg = 5.f;                 // ★ 战斗部质量（固定铁坨）

    // Nuclear（→ NuclearWarhead: 能量 + 等离子体质量）
    float yield_J       = 4.184e13f;   // 10 kt TNT
    float plasmaMass_kg = 100.f;
};
