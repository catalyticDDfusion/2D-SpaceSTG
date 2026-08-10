#pragma once
#include "../cmd/ShipCapabilities.h"
#include "../system/armor/Material.h"  // Material
#include "../system/armor/ArmorPlate.h"     // HullSection, ModuleSpec, ModuleType
#include "../system/weapon/AmmoType.h"       // AmmoType
#include <vector>

struct MissileAmmoType;  // 前向声明，PrefabShips 提供全局常量

// ============================================================
// ShipConfig — 舰船配置 (纯数据)
// ============================================================
// 描述一艘船的全部子系统组成。
// ShipEntity 根据它组装自身，Cmd 层根据它生成 ShipCapabilities。
// PrefabShips 提供预定义的静态实例。
// ============================================================

struct ShipConfig {
    const char* name     = "Unnamed";
    const char* prefabId = "unnamed";

    // ── 基类类型 ──
    enum class BaseClass { Body, Rocket };
    BaseClass baseClass = BaseClass::Rocket;

    // ── 运动参数 ──
    float dryMass_kg         = 80.f;
    float maxAngularVel_dps  = 240.f;
    float angularAccel_dps2  = 360.f;

    // ── 引擎 ──
    struct EngineConfig {
        enum Type { None, Fusion, Chemical };
        Type type             = None;

        // ─ 聚变引擎参数 (FusionEngine) ─
        float reactorVolume   = 1000.f;   // 反应堆容积 (m³)
        float expansionRatio  = 50.f;     // 喷管膨胀比
        float deutCapacity_kg = 50000.f;
        float h2oCapacity_kg  = 450000.f;

        // ─ 化学/简化引擎参数 (Rocket) ─
        float maxThrust_N         = 0.f;
        float exhaustVelocity_mps = 25000.f;
        float propellantMass_kg   = 100.f;
    } engine;

    // ── 主炮 ──
    struct GunDef {
        float                  cooldown_s = 0.5f;
        std::vector<AmmoSlot>  slots;      // 多弹种混装
    };
    std::vector<GunDef> guns;

    // ── 导弹 ──
    struct MissileDef {
        float                 cooldown_s = 10.f;
        int                   capacity   = 10;
        const MissileAmmoType* ammo    = nullptr;  // 指向 PrefabShips 全局常量
    };
    std::vector<MissileDef> missiles;

    // ── CIWS ──
    bool     hasCIWS            = false;
    float    ciwsClosingTime_s  = 4.f;
    float    ciwsCooldown_s     = 0.03f;
    AmmoType ciwsAmmo;
    int      ciwsAmmoCapacity   = 5000;

    // ── 装甲 ──
    bool hasArmor = false;
    float blockWidth_m = 0.1f;  // 甲块宽度 (Player 0.01m, Enemy 0.1m)
    struct ArmorLayerDef {
        const char* name;
        const Material* material;
        float thickness_m;
        bool isReflective = false;
        std::vector<HullSection> hullSections;  // 该层船体轮廓
    };
    std::vector<ArmorLayerDef> armorLayers;
    std::vector<ModuleSpec> modules;  // 内部模块布局

    // ── 传感器 ──
    bool  hasRadar       = false;
    bool  canTrackTarget = false;
    float radarRange_m   = 0.f;

    // ── 电子战 ──
    bool hasECM   = false;
    bool hasDecoy = false;

    // ── 乘员 ──
    bool  hasCrew    = false;
    float crewHP     = 100.f;

    // ── 特殊 ──
    bool canRepair = false;

    // ── 能力标签 (覆盖自动推导) ──
    bool forceNoRadar = false;
    bool forceNoECM   = false;

    // ── 尺寸 (用于转动惯量推算) ──
    float colliderW = 50.f;
    float colliderH = 100.f;

    // ============================================================
    // 工厂方法：从配置生成能力清单
    // ============================================================
    ShipCapabilities toCapabilities() const {
        ShipCapabilities caps;

        // ── 推进 ──
        caps.canThrust      = (engine.type != EngineConfig::None);
        caps.canAfterburner = (engine.type == EngineConfig::Fusion);
        caps.engineType     = (engine.type == EngineConfig::Fusion) ? EngineType::Fusion
                            : (engine.type == EngineConfig::Chemical) ? EngineType::Chemical
                            : EngineType::None;

        // ── 武器 ──
        caps.canFireGun       = !guns.empty();
        caps.gunSlots         = static_cast<int>(guns.size());
        caps.canLaunchMissile = !missiles.empty();
        caps.missileSlots     = static_cast<int>(missiles.size());
        caps.canCIWS          = hasCIWS;

        // ── 传感器 ──
        caps.canRadar       = hasRadar && !forceNoRadar;
        caps.canTrackTarget = canTrackTarget;
        caps.radarRange_m   = radarRange_m;

        // ── 防御 ──
        caps.hasArmor    = !armorLayers.empty();
        caps.armorLayers = static_cast<int>(armorLayers.size());

        // ── 机动 ──
        caps.maxTurnRate_dps = maxAngularVel_dps;
        caps.maxAccel_gees   = 0.f;  // 由引擎运行时计算

        // ── 电子战 ──
        caps.canECM   = hasECM && !forceNoECM;
        caps.canDecoy = hasDecoy;

        // ── 乘员 ──
        caps.hasCrew = hasCrew;

        // ── 特殊 ──
        caps.canRepair = canRepair;

        return caps;
    }
};
