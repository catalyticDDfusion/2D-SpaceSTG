#include "ShipHardware.h"
#include "../system/weapon/warhead/NuclearWarhead.h"
#include "../system/weapon/warhead/KineticWarhead.h"
#include <cassert>
#include <cstring>

namespace {


// ── 模块索引查找（按 id 交叉引用，仅配置期解析）──
int findModuleIndex(const std::vector<ShipModule>& modules, const char* id) {
    if (!id) return -1;
    for (int i = 0; i < static_cast<int>(modules.size()); ++i)
        if (modules[i].id && std::strcmp(modules[i].id, id) == 0)
            return i;
    return -1;
}

// ── WarheadDef → Warhead 实例 ──
std::unique_ptr<Warhead> makeWarhead(const WarheadDef& w) {
    if (w.kind == WarheadDef::Kind::Nuclear)
        return std::make_unique<NuclearWarhead>(w.yield_J, w.plasmaMass_kg);
    return std::make_unique<KineticWarhead>(w.material, w.radius_m, w.length_m);
}

// ── LaunchProfile → LaunchCommand（拦截弹 baseCmd 用）──
LaunchCommand launchCommandFromProfile(const LauncherDef::LaunchProfile& p) {
    LaunchCommand c;
    c.guidance        = p.guidance;
    c.navGain         = p.navGain;
    c.fuze            = p.fuze;
    c.proxDist        = p.proxDist;
    c.contactStandoff = p.contactStandoff;
    c.isInterceptor   = p.isInterceptor;
    return c;
}

}  // namespace

// ============================================================
// Build — 配置 → 运行时硬件（装甲 + 子系统模块）
// ============================================================

void ShipHardware::Build(ShipHardware& out, ArmorSystem& armor,
                         const ShipConfig& cfg, int ownerType) {
    // ── 重置输出（就地清空，不做任何移动）──
    out.guns.clear(); out.ciws.clear();
    out.missileSlots.clear(); out.tankSlots.clear(); out.warheads.clear();
    out.hasEngine = false; out.engineModuleId = -1; out.nozzleModuleId = -1;
    out.engine = EngineDef{};
    out.combat = cfg.combat;
    out.installedCaps = DeriveInstalled(cfg);

    // ── 装甲几何 ──
    armor.SetBlockWidth(cfg.blockWidth_m);
    for (size_t li = 0; li < cfg.layers.size(); ++li) {
        const auto& layer = cfg.layers[li];
        armor.AddLayer(layer.name, layer.material, layer.thickness_m);
        if (layer.isReflective)
            armor.SetLayerReflective(static_cast<int>(li), true);
        if (!layer.hullSections.empty())
            armor.BuildHull(static_cast<int>(li), layer.hullSections);
    }
    // 模块几何：顺序 = cfg.modules 顺序 → 装甲模块索引与配置下标对齐
    std::vector<ModuleSpec> specs;
    specs.reserve(cfg.modules.size());
    for (const auto& m : cfg.modules) specs.push_back(m.geom);
    if (!specs.empty()) armor.BuildModules(specs);

    // ── 子系统装配 ──
    int nLauncher = 0;
    for (const auto& m : cfg.modules)
        if (m.role == ModuleRole::Launcher) ++nLauncher;
    out.missileSlots.reserve(nLauncher);   // ★ 预留：保证槽位地址稳定（自指针）

    for (int i = 0; i < static_cast<int>(cfg.modules.size()); ++i) {
        const auto& m = cfg.modules[i];

        switch (m.role) {
        case ModuleRole::Gun: {
            Gun g(m.gun.cooldown_s, m.gun.muzzleDist_m, ownerType, m.gun.slots);
            g.bindModule(&armor, i);
            out.guns.push_back(g);
            break;
        }
        case ModuleRole::Ciws: {
            Ciws c(m.ciws.ammo, m.ciws.capacity, m.ciws.cooldown_s,
                   ownerType, m.ciws.closingTime_s, m.ciws.muzzleDist_m);
            c.bindModule(&armor, i);
            out.ciws.push_back(c);
            break;
        }
        case ModuleRole::Launcher: {
            // ★ 结构性不变量：发射器必须指向本舰存在的弹药架模块
            int magIdx = findModuleIndex(cfg.modules, m.launcher.magazineModuleId);
            assert(magIdx >= 0 && cfg.modules[magIdx].role == ModuleRole::Magazine);
            const auto& magDef = cfg.modules[magIdx].magazine;

            auto wh = makeWarhead(magDef.ammo.warhead);
            const Warhead* whp = wh.get();
            out.warheads.push_back(std::move(wh));   // 指向堆上战斗部，地址稳定

            MissileAmmoType ammo = BuildMissileAmmo(magDef.ammo, *whp);

            out.missileSlots.emplace_back();
            auto& slot = out.missileSlots.back();    // 预留后地址稳定
            slot.mission       = m.launcher.mission;
            slot.profile       = m.launcher.profile;
            slot.canBeamRiding = m.launcher.canBeamRiding;

            slot.mag.init(ammo, magDef.capacity);
            slot.mag.bindModule(&armor, magIdx);

            slot.launcher = MissileLauncher(m.launcher.cooldown_s, ownerType);
            slot.launcher.setMagazine(&slot.mag);
            slot.launcher.bindModule(&armor, i);
            slot.launcher.setBaseCmd(launchCommandFromProfile(m.launcher.profile));
            break;
        }
        case ModuleRole::Tank:
            out.tankSlots.push_back({ m.tank, i });
            break;
        case ModuleRole::Engine:
            assert(!out.hasEngine);   // ★ 引擎 ≤1（当前单推进）
            out.hasEngine      = true;
            out.engineModuleId = i;
            out.engine         = m.engine;
            break;
        case ModuleRole::Nozzle:
            out.nozzleModuleId = i;
            break;
        default:   // Hull / 未知角色：仅装甲几何，无子系统
            break;
        }
    }
}

// ============================================================
// DeriveInstalled — 从模块清单推导"已安装"能力（静态）
// ============================================================

ShipCapabilities ShipHardware::DeriveInstalled(const ShipConfig& cfg) {
    ShipCapabilities caps;
    for (const auto& m : cfg.modules) {
        switch (m.role) {
        case ModuleRole::Gun:      caps.canFireGun = true; caps.gunSlots++; break;
        case ModuleRole::Launcher: caps.canLaunchMissile = true; caps.missileSlots++; break;
        case ModuleRole::Ciws:     caps.canCIWS = true; break;
        case ModuleRole::Engine:
            caps.canThrust = (m.engine.type != EngineDef::Type::None);
            caps.canAfterburner = (m.engine.type == EngineDef::Type::Fusion);
            caps.engineType = (m.engine.type == EngineDef::Type::Fusion) ? EngineType::Fusion
                            : (m.engine.type == EngineDef::Type::Chemical) ? EngineType::Chemical
                            : EngineType::None;
            break;
        default: break;
        }
    }
    caps.hasArmor     = !cfg.layers.empty();
    caps.armorLayers  = static_cast<int>(cfg.layers.size());
    caps.maxTurnRate_dps = cfg.maxAngularVel_dps;
    caps.canTrackTarget = cfg.canTrackTarget;
    caps.radarRange_m   = cfg.radarRange_m;
    caps.canRadar       = cfg.canTrackTarget && !cfg.forceNoRadar;
    caps.canECM         = cfg.hasECM && !cfg.forceNoECM;
    caps.canDecoy       = cfg.hasDecoy;
    caps.hasCrew        = cfg.hasCrew;
    caps.canRepair      = cfg.canRepair;
    caps.maxAccel_gees  = 0.f;   // 由引擎运行时计算
    return caps;
}

// ============================================================
// BuildMissileAmmo — MissileAmmoDef + 战斗部实例 → MissileAmmoType
// ============================================================

MissileAmmoType ShipHardware::BuildMissileAmmo(const MissileAmmoDef& d,
                                               const Warhead& warhead) {
    MissileAmmoType a;
    a.name                = d.name;
    a.dryMass_kg          = d.dryMass_kg;
    a.propellantMass_kg   = d.propellantMass_kg;
    a.thrust_N            = d.thrust_N;
    a.exhaustVelocity_mps = d.exhaustVelocity_mps;
    a.warhead             = &warhead;
    a.defaultGuidance     = d.defaultGuidance;
    a.defaultNavGain      = d.defaultNavGain;
    a.defaultFuze         = d.defaultFuze;
    a.defaultProxDist     = d.defaultProxDist;
    a.defaultStandoff     = d.defaultStandoff;
    a.bodyScheme          = d.bodyScheme;
    a.bodyThickness       = d.bodyThickness;
    a.bodyLength          = d.bodyLength;
    a.bodyWidth           = d.bodyWidth;
    a.ammoPerShot         = d.ammoPerShot;
    a.color               = d.color;
    return a;
}

// ============================================================
// FindEngine — 查找引擎模块
// ============================================================

const EngineDef* ShipHardware::FindEngine(const ShipConfig& cfg) {
    for (const auto& m : cfg.modules)
        if (m.role == ModuleRole::Engine) return &m.engine;
    return nullptr;
}

// ============================================================
// 查询
// ============================================================

ShipHardware::MissileSlot* ShipHardware::slotByMission(LauncherDef::Mission m) {
    for (auto& slot : missileSlots)
        if (slot.mission == m) return &slot;
    return nullptr;
}

const ShipHardware::MissileSlot* ShipHardware::slotByMission(LauncherDef::Mission m) const {
    return const_cast<ShipHardware*>(this)->slotByMission(m);
}

ShipHardware::MissileSlot* ShipHardware::slotWithBeamRiding() {
    for (auto& slot : missileSlots)
        if (slot.canBeamRiding) return &slot;
    return nullptr;
}

const ShipHardware::MissileSlot* ShipHardware::slotWithBeamRiding() const {
    return const_cast<ShipHardware*>(this)->slotWithBeamRiding();
}

const Gun* ShipHardware::primaryGun() const {
    for (const auto& g : guns)
        if (g.isAlive()) return &g;
    return guns.empty() ? nullptr : &guns[0];
}
