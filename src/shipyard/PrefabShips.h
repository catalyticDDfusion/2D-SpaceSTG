#pragma once
#include "ShipConfig.h"

// ============================================================
// PrefabShips — 预制舰船库 (静态工厂)
// ============================================================
// 所有参数全部收敛进 ShipConfig（含设备模块几何 + 角色载荷）。
// 装配器 ShipHardware::Build 根据配置生成运行时子系统。
// ============================================================

namespace PrefabShips {

    // ── 玩家标准船 ──
    ShipConfig PlayerStandard();

    // ── 敌人标准船 ──
    ShipConfig EnemyStandard();

}  // namespace PrefabShips
