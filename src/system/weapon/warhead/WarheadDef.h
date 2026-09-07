#pragma once
#include "../../armor/Material.h"   // Material, Materials

// ============================================================
// WarheadDef — 战斗部定义（配置层纯数据）
// ============================================================
// 导弹发射时据此自造自持其运行时战斗部实例（见 Missile 构造 / Missile.cpp 的
// makeWarhead 工厂），不再由装配器注入跨容器指针。
// 位于独立头文件：MissileAmmoType 内嵌它（弹种 + 战斗部放一起），
// 同时被 MissileRegistry（解析）与编辑器（属性面板）消费。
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

    // 战斗部运行时质量 (kg)：动能 = 固定质量 mass_kg；核弹 = 等离子体质量
    // （与 NuclearWarhead 基类 mass_kg=plasmaMass 的语义一致；导弹干质量据此推）。
    float runtimeMass_kg() const {
        return (kind == Kind::Nuclear) ? plasmaMass_kg : mass_kg;
    }
};
