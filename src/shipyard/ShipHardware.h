#pragma once
#include "ShipConfig.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/weapon/Gun.h"
#include "../system/weapon/Ciws.h"
#include "../system/weapon/MissileMagazine.h"
#include "../system/weapon/MissileLauncher.h"
#include "../system/weapon/warhead/Warhead.h"
#include "../cmd/ShipCapabilities.h"
#include <vector>
#include <memory>

// ============================================================
// ShipHardware — 舰船运行时硬件（装配器输出）
// ============================================================
// ShipConfig → ShipHardware::Build() 生成全部子系统模块，
// 每个武器/储罐绑定到自身装甲模块（可摧毁，isAlive 自动生效）。
// 实体（ShipPlayer/ShipEnemy）持有它作为模块集合。
// ============================================================

struct ShipHardware {
    // ── 武器模块（按装甲模块索引绑定）──
    std::vector<Gun>  guns;
    std::vector<Ciws> ciws;

    // ── 导弹：每个 Launcher 模块 + 其 Magazine 模块 ──
    struct MissileSlot {
        MissileMagazine mag;
        MissileLauncher launcher{0.f, 0};   // Build 时重建（发射器无默认构造）
        LauncherDef::Mission mission = LauncherDef::Mission::AntiShip;
        LauncherDef::LaunchProfile profile;
        bool canBeamRiding = false;
    };
    std::vector<MissileSlot> missileSlots;

    // ── 流体储罐（role==Tank → 实体用于组装 FluidSystem）──
    struct TankSlot { TankDef def; int moduleId = -1; };
    std::vector<TankSlot> tankSlots;

    // ── 引擎（role==Engine，≤1）──
    EngineDef engine;
    bool hasEngine = false;
    int  engineModuleId = -1;

    // ── 尾焰锚点（role==Nozzle）──
    int nozzleModuleId = -1;

    // ── 战斗部实例（由 WarheadDef 装配，随硬件存活）──
    std::vector<std::unique_ptr<Warhead>> warheads;

    // ── 已安装能力 + 交战规则 ──
    ShipCapabilities installedCaps;
    CombatDef        combat;

    // ════════════════════════════════════════════════════════
    // 装配器：就地填充 out（不移动，保证 MissileSlot 内部自指针稳定）
    // ════════════════════════════════════════════════════════
    static void Build(ShipHardware& out, ArmorSystem& armor,
                      const ShipConfig& cfg, int ownerType);

    // 能力推导（静态：已安装模块）
    static ShipCapabilities DeriveInstalled(const ShipConfig& cfg);

    // 弹种转换（MissileAmmoDef + 战斗部实例 → MissileAmmoType）
    static MissileAmmoType BuildMissileAmmo(const MissileAmmoDef& def,
                                            const Warhead& warhead);

    // 引擎模块查找（敌舰 Rocket 基类初始化用）
    static const EngineDef* FindEngine(const ShipConfig& cfg);

    // ── 查询 ──
    MissileSlot* slotByMission(LauncherDef::Mission m);
    const MissileSlot* slotByMission(LauncherDef::Mission m) const;
    MissileSlot* slotWithBeamRiding();
    const MissileSlot* slotWithBeamRiding() const;
    const Gun* primaryGun() const;
};
