#pragma once
#include "ShipConfig.h"
#include "../system/weapon/MissileAmmoType.h"
class NuclearWarhead;
class KineticWarhead;

// ============================================================
// PrefabShips — 预制舰船库 (静态工厂)
// ============================================================
// 定义游戏中所有船的完整配置 + 全局弹药常量。
// ShipEntity 根据 ShipConfig 组装子系统，
// Cmd 层根据 ShipConfig::toCapabilities() 决定行为。
// ============================================================

namespace PrefabShips {

    // ── 全局弹药常量 (解决多处 static local 重复) ──
    extern const NuclearWarhead NUKE_10KT;
    extern const KineticWarhead KINETIC_WARHEAD;
    extern const MissileAmmoType HVAR;
    extern const MissileAmmoType KINETIC_INTERCEPTOR;

    // ── 玩家标准船 ──
    ShipConfig PlayerStandard();

    // ── 敌人标准船 ──
    ShipConfig EnemyStandard();

}  // namespace PrefabShips
