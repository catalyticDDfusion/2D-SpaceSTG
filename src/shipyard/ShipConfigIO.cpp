#include "ShipConfigIO.h"
#include "ValueParse.h"
#include <fstream>
#include <cstring>
#include <filesystem>

// ════════════════════════════════════════════════════════════
// 格式版本（D3）：save 写出 version = N，load 接受任意 ≤ 当前版本。
// 字段改名/新增需要旧文件迁移时，在此递增并按版本分支处理。
// ════════════════════════════════════════════════════════════
namespace {
constexpr int kFormatVersion = 2;
}

// ============================================================
// 舰船 txt 格式 (data/ships/<prefabId>.txt)
// ============================================================
// 行语法（只有 5 种行）：
//   # 注释
//   [节名.子节名]    节头 → 切换写入目标（可重复 = 数组元素）
//   key = value     字段
//   （空行忽略）
//
// 值类型：
//   float/int  → C 十进制（%.9g 写出，9 位有效数字保证 float 无损往返）
//   bool       → true / false
//   string     → 裸 token 或 "带引号字符串"（支持 \" \\ 转义）
//   color      → r,g,b（0-255）
//   enum       → 裸 token 查枚举表
//   material   → 裸 token 查材料表（Steel/Tungsten/Aluminum/Titanium）
//
// 节表（详见 ShipConfig.h 各 struct）：
//   [layer] / [layer.section]
//   [module] / [module.gun] / [module.gun.slot]
//   [module.launcher]
//   [module.magazine] / [module.magazine.ammo] / [module.magazine.ammo.warhead]
//   [module.ciws] / [module.tank] / [module.engine]
//   [combat] / [combat.nuke] / [control]
// 顶层标量直接写在文件根部（无名节）。
// ============================================================

namespace {

// ════════════════════════════════════════════════════════════
// 枚举表（string ↔ value；值须与各 enum class 默认序一致）
// ════════════════════════════════════════════════════════════
struct EnumEntry { const char* name; int value; };

const EnumEntry kBaseClass[]   = { {"Body",0}, {"Rocket",1} };
const EnumEntry kShape[]       = { {"Rect",0}, {"Trap",1}, {"Oct",2} };
const EnumEntry kModuleType[]  = { {"Structure",0}, {"Attack",1}, {"PowerGen",2},
                                   {"PowerStorage",3}, {"Crew",4}, {"Propulsion",5},
                                   {"Ammo",6} };
const EnumEntry kRole[]        = { {"Hull",0}, {"Gun",1}, {"Launcher",2}, {"Magazine",3},
                                   {"Ciws",4}, {"Tank",5}, {"Engine",6}, {"Nozzle",7} };
const EnumEntry kEngineType[]  = { {"None",0}, {"Fusion",1}, {"Chemical",2} };
const EnumEntry kWarheadKind[] = { {"Kinetic",0}, {"Nuclear",1} };
const EnumEntry kFuze[]        = { {"Proximity",0}, {"Contact",1} };
const EnumEntry kFluid[]       = { {"Deut",0}, {"H2O",1} };
const EnumEntry kMission[]     = { {"AntiShip",0}, {"Interceptor",1} };

template <size_t N>
bool enumFrom(const EnumEntry (&t)[N], const std::string& s, int& out) {
    for (const auto& e : t) if (s == e.name) { out = e.value; return true; }
    return false;
}

// ════════════════════════════════════════════════════════════
// 值解析辅助 — 全部来自 ValueParse.h（D2：与编辑器共用，杜绝精度分叉）
// ════════════════════════════════════════════════════════════
using ValueParse::trim;
using ValueParse::parseFloat;
using ValueParse::parseInt;
using ValueParse::parseBool;
using ValueParse::parseString;
using ValueParse::parseColor;

// ════════════════════════════════════════════════════════════
// 读状态
// ════════════════════════════════════════════════════════════

struct ParseCtx {
    enum class Sub {
        Top, Layer, LayerSection,
        Module, ModuleGun, ModuleGunSlot,
        ModuleLauncher,
        ModuleMagazine, ModuleMagazineAmmo, ModuleMagazineWarhead,
        ModuleCiws, ModuleTank, ModuleEngine,
        Combat, CombatNuke, Control
    };

    ShipConfigIO::ShipDocument* doc = nullptr;
    HullLayerDef* layer = nullptr;
    ShipModule*  mod = nullptr;
    Sub sub = Sub::Top;
    int  line = 0;
    std::string err;

    // 字符串驻留：deque 保证 push 后元素地址稳定，c_str() 有效
    const char* intern(const std::string& s) { return doc->strings.emplace_back(s).c_str(); }

    bool fail(const std::string& msg) {
        if (err.empty()) err = "line " + std::to_string(line) + ": " + msg;
        return false;
    }
};

// 字段写入辅助（解析失败 → ctx.fail 记录行号）
bool setF(ParseCtx& c, float& dst, const std::string& v) {
    float f; if (!parseFloat(v, f)) return c.fail("bad number: '" + v + "'");
    dst = f; return true;
}
bool setI(ParseCtx& c, int& dst, const std::string& v) {
    int i; if (!parseInt(v, i)) return c.fail("bad int: '" + v + "'");
    dst = i; return true;
}
bool setB(ParseCtx& c, bool& dst, const std::string& v) {
    bool b; if (!parseBool(v, b)) return c.fail("bad bool: '" + v + "'");
    dst = b; return true;
}
bool setC(ParseCtx& c, sf::Color& dst, const std::string& v) {
    sf::Color col; if (!parseColor(v, col)) return c.fail("bad color: '" + v + "'");
    dst = col; return true;
}
bool setS(ParseCtx& c, const char*& dst, const std::string& v) {
    std::string s; if (!parseString(v, s)) return c.fail("bad string: '" + v + "'");
    dst = s.empty() ? nullptr : c.intern(s);
    return true;
}
template <size_t N>
bool setE(ParseCtx& c, int& dst, const EnumEntry (&t)[N], const std::string& v) {
    int e; if (!enumFrom(t, v, e)) return c.fail("unknown enum value: '" + v + "'");
    dst = e; return true;
}
bool setM(ParseCtx& c, const Material*& dst, const std::string& v) {
    const Material* m = ShipConfigIO::materialByName(v.c_str());
    if (!m) return c.fail("unknown material: '" + v + "'");
    dst = m; return true;
}

// ════════════════════════════════════════════════════════════
// 各节字段分发
// ════════════════════════════════════════════════════════════

bool applyTop(ParseCtx& c, const std::string& k, const std::string& v) {
    ShipConfig& s = c.doc->cfg;
    if (k == "version") {
        // 格式版本（D3）：接受并忽略。未来做字段迁移时在此按版本分支。
        int ver; if (!parseInt(v, ver)) return c.fail("bad version: '" + v + "'");
        if (ver > kFormatVersion)
            return c.fail("file format version " + v + " is newer than supported "
                          + std::to_string(kFormatVersion));
        return true;
    }
    if (k == "prefabId")       return setS(c, s.prefabId, v);
    if (k == "name")           return setS(c, s.name, v);
    if (k == "baseClass")      { int e; if (!setE(c, e, kBaseClass, v)) return false; s.baseClass = (ShipConfig::BaseClass)e; return true; }
    if (k == "structureMass") return setF(c, s.structureMass_kg, v);
    if (k == "maxAngularVel")  return setF(c, s.maxAngularVel_dps, v);
    if (k == "angularAccel")   return setF(c, s.angularAccel_dps2, v);
    if (k == "blockWidth")     return setF(c, s.blockWidth_m, v);
    if (k == "colliderW")      return setF(c, s.colliderW, v);
    if (k == "colliderH")      return setF(c, s.colliderH, v);
    if (k == "hasCrew")        return setB(c, s.hasCrew, v);
    if (k == "crewHP")         return setF(c, s.crewHP, v);
    if (k == "canTrackTarget") return setB(c, s.canTrackTarget, v);
    if (k == "radarRange")     return setF(c, s.radarRange_m, v);
    if (k == "hasECM")         return setB(c, s.hasECM, v);
    if (k == "hasDecoy")       return setB(c, s.hasDecoy, v);
    if (k == "canRepair")      return setB(c, s.canRepair, v);
    if (k == "forceNoRadar")   return setB(c, s.forceNoRadar, v);
    if (k == "forceNoECM")     return setB(c, s.forceNoECM, v);
    return c.fail("unknown top-level key: '" + k + "'");
}

bool applyLayer(ParseCtx& c, const std::string& k, const std::string& v) {
    HullLayerDef& L = *c.layer;
    if (k == "material")   return setM(c, L.material, v);
    if (k == "thickness")  return setF(c, L.thickness_m, v);
    if (k == "reflective") return setB(c, L.isReflective, v);
    return c.fail("unknown [layer] key: '" + k + "'");
}

bool applySection(ParseCtx& c, const std::string& k, const std::string& v) {
    HullSection& s = c.layer->hullSections.back();
    if (k == "yStart")   return setF(c, s.yStart, v);
    if (k == "yEnd")     return setF(c, s.yEnd, v);
    if (k == "wStart")   return setF(c, s.wStart, v);
    if (k == "wEnd")     return setF(c, s.wEnd, v);
    if (k == "segments") return setI(c, s.segments, v);
    return c.fail("unknown [layer.section] key: '" + k + "'");
}

bool applyModule(ParseCtx& c, const std::string& k, const std::string& v) {
    ShipModule& m = *c.mod;
    ModuleSpec& g = m.geom;
    if (k == "id")         return setS(c, m.id, v);
    if (k == "name")       return setS(c, g.name, v);
    if (k == "role")       { int e; if (!setE(c, e, kRole, v)) return false; m.role = (ModuleRole)e; return true; }
    if (k == "shape")      { int e; if (!setE(c, e, kShape, v)) return false; g.shape = (ModuleShape)e; return true; }
    if (k == "cx")         return setF(c, g.cx, v);
    if (k == "cy")         return setF(c, g.cy, v);
    if (k == "hw")         return setF(c, g.hw, v);
    if (k == "hh")         return setF(c, g.hh, v);
    if (k == "bottomHW")   return setF(c, g.bottomHW, v);
    if (k == "material")   return setM(c, g.material, v);
    if (k == "thickness")  return setF(c, g.thickness, v);
    if (k == "color")      return setC(c, g.color, v);
    if (k == "type")       { int e; if (!setE(c, e, kModuleType, v)) return false; g.type = (ModuleType)e; return true; }
    if (k == "canCookoff") return setB(c, m.canCookoff, v);
    return c.fail("unknown [module] key: '" + k + "'");
}

bool applyModuleGun(ParseCtx& c, const std::string& k, const std::string& v) {
    GunDef& g = c.mod->gun;
    if (k == "cooldown")   return setF(c, g.cooldown_s, v);
    if (k == "muzzleDist") return setF(c, g.muzzleDist_m, v);
    return c.fail("unknown [module.gun] key: '" + k + "'");
}

bool applyModuleGunSlot(ParseCtx& c, const std::string& k, const std::string& v) {
    AmmoSlot& s = c.mod->gun.slots.back();
    AmmoType& a = s.ammo;
    if (k == "name")       return setS(c, a.name, v);
    if (k == "material")   return setM(c, a.projMaterial, v);
    if (k == "radius")     return setF(c, a.projRadius_m, v);
    if (k == "length")     return setF(c, a.projLength_m, v);
    if (k == "speed")      return setF(c, a.bulletSpeed, v);
    if (k == "color")      return setC(c, a.color, v);
    if (k == "ammoPerShot")return setI(c, a.ammoPerShot, v);
    if (k == "tracerWidth")return setF(c, a.tracerWidth, v);
    if (k == "capacity")   return setI(c, s.capacity, v);
    return c.fail("unknown [module.gun.slot] key: '" + k + "'");
}

bool applyModuleLauncher(ParseCtx& c, const std::string& k, const std::string& v) {
    LauncherDef& l = c.mod->launcher;
    if (k == "cooldown") return setF(c, l.cooldown_s, v);
    return c.fail("unknown [module.launcher] key: '" + k + "'");
}

bool applyModuleMagazine(ParseCtx& c, const std::string& k, const std::string& v) {
    MagazineDef& m = c.mod->magazine;
    if (k == "mission")         { int e; if (!setE(c, e, kMission, v)) return false; m.mission = (MagazineDef::Mission)e; return true; }
    if (k == "canBeamRiding")   return setB(c, m.canBeamRiding, v);
    if (k == "capacity")        return setI(c, m.capacity, v);
    return c.fail("unknown [module.magazine] key: '" + k + "'");
}

bool applyModuleMagazineAmmo(ParseCtx& c, const std::string& k, const std::string& v) {
    MissileAmmoType& a = c.mod->magazine.ammo;
    if (k == "name")            return setS(c, a.name, v);
    if (k == "dryMass")         return setF(c, a.dryMass_kg, v);
    if (k == "propellantMass")  return setF(c, a.propellantMass_kg, v);
    if (k == "thrust")          return setF(c, a.thrust_N, v);
    if (k == "exhaustVelocity") return setF(c, a.exhaustVelocity_mps, v);
    if (k == "defaultNavGain")  return setF(c, a.defaultNavGain, v);
    if (k == "defaultFuze")     { int e; if (!setE(c, e, kFuze, v)) return false; a.defaultFuze = (FuzeMode)e; return true; }
    if (k == "defaultProxDist") return setF(c, a.defaultProxDist, v);
    if (k == "defaultStandoff") return setF(c, a.defaultStandoff, v);
    if (k == "bodyMaterial")    return setM(c, a.bodyScheme, v);
    if (k == "bodyThickness")   return setF(c, a.bodyThickness, v);
    if (k == "bodyLength")      return setF(c, a.bodyLength, v);
    if (k == "bodyWidth")       return setF(c, a.bodyWidth, v);
    if (k == "ammoPerShot")     return setI(c, a.ammoPerShot, v);
    if (k == "color")           return setC(c, a.color, v);
    return c.fail("unknown [module.magazine.ammo] key: '" + k + "'");
}

bool applyModuleMagazineWarhead(ParseCtx& c, const std::string& k, const std::string& v) {
    WarheadDef& w = c.mod->magazine.ammo.warheadDef;
    if (k == "kind")        { int e; if (!setE(c, e, kWarheadKind, v)) return false; w.kind = (WarheadDef::Kind)e; return true; }
    if (k == "material")    return setM(c, w.material, v);
    if (k == "radius")      return setF(c, w.radius_m, v);
    if (k == "length")      return setF(c, w.length_m, v);
    if (k == "yield")       return setF(c, w.yield_J, v);
    if (k == "plasmaMass")  return setF(c, w.plasmaMass_kg, v);
    return c.fail("unknown [module.magazine.ammo.warhead] key: '" + k + "'");
}

bool applyModuleCiws(ParseCtx& c, const std::string& k, const std::string& v) {
    CiwsDef& ci = c.mod->ciws;
    AmmoType& a = ci.ammo;
    if (k == "cooldown")    return setF(c, ci.cooldown_s, v);
    if (k == "closingTime") return setF(c, ci.closingTime_s, v);
    if (k == "muzzleDist")  return setF(c, ci.muzzleDist_m, v);
    if (k == "capacity")    return setI(c, ci.capacity, v);
    if (k == "name")        return setS(c, a.name, v);
    if (k == "material")    return setM(c, a.projMaterial, v);
    if (k == "radius")      return setF(c, a.projRadius_m, v);
    if (k == "length")      return setF(c, a.projLength_m, v);
    if (k == "speed")       return setF(c, a.bulletSpeed, v);
    if (k == "color")       return setC(c, a.color, v);
    if (k == "ammoPerShot") return setI(c, a.ammoPerShot, v);
    if (k == "tracerWidth") return setF(c, a.tracerWidth, v);
    return c.fail("unknown [module.ciws] key: '" + k + "'");
}

bool applyModuleTank(ParseCtx& c, const std::string& k, const std::string& v) {
    TankDef& t = c.mod->tank;
    if (k == "fluid")          { int e; if (!setE(c, e, kFluid, v)) return false; t.fluid = (FluidType)e; return true; }
    if (k == "capacity")       return setF(c, t.capacity_kg, v);
    if (k == "priority")       return setI(c, t.priority, v);
    if (k == "reserveFraction")return setF(c, t.reserveFraction, v);
    return c.fail("unknown [module.tank] key: '" + k + "'");
}

bool applyModuleEngine(ParseCtx& c, const std::string& k, const std::string& v) {
    EngineDef& e = c.mod->engine;
    if (k == "type")           { int e2; if (!setE(c, e2, kEngineType, v)) return false; e.type = (EngineDef::Type)e2; return true; }
    if (k == "reactorVolume")  return setF(c, e.reactorVolume_m3, v);
    if (k == "expansionRatio") return setF(c, e.expansionRatio, v);
    if (k == "maxThrust")      return setF(c, e.maxThrust_N, v);
    if (k == "exhaustVelocity")return setF(c, e.exhaustVelocity_mps, v);
    if (k == "propellantMass") return setF(c, e.propellantMass_kg, v);
    return c.fail("unknown [module.engine] key: '" + k + "'");
}

bool applyCombat(ParseCtx& c, const std::string& k, const std::string& v) {
    CombatDef& cd = c.doc->cfg.combat;
    if (k == "phi")                return setF(c, cd.phi, v);
    if (k == "ciwsMaxTime")        return setF(c, cd.ciwsMaxTime, v);
    if (k == "asmSalvoCount")      return setI(c, cd.asmSalvoCount, v);
    if (k == "maxBatchesPerShip")  return setI(c, cd.maxBatchesPerShip, v);
    if (k == "maxBatchesGlobal")   return setI(c, cd.maxBatchesGlobal, v);
    if (k == "batchSize")          return setI(c, cd.batchSize, v);
    return c.fail("unknown [combat] key: '" + k + "'");
}

bool applyCombatNuke(ParseCtx& c, const std::string& k, const std::string& v) {
    CombatDef::NukeProfile& n = c.doc->cfg.combat.nuke;
    if (k == "proxDist")       return setF(c, n.proxDist, v);
    if (k == "contactStandoff")return setF(c, n.contactStandoff, v);
    if (k == "navGain")        return setF(c, n.navGain, v);
    return c.fail("unknown [combat.nuke] key: '" + k + "'");
}

bool applyControl(ParseCtx& c, const std::string& k, const std::string& v) {
    ControlDef& cd = c.doc->cfg.control;
    if (k == "throttleMin")    return setF(c, cd.throttleMin, v);
    if (k == "throttleMax")    return setF(c, cd.throttleMax, v);
    if (k == "afterburnerMax") return setF(c, cd.afterburnerMax, v);
    return c.fail("unknown [control] key: '" + k + "'");
}

// 节头处理：切换写入目标（可重复节 = 追加数组元素）
bool handleSection(ParseCtx& c, const std::string& name) {
    if (name == "layer") {
        c.doc->cfg.layers.emplace_back();
        c.layer = &c.doc->cfg.layers.back();
        c.sub = ParseCtx::Sub::Layer;
        return true;
    }
    if (name == "layer.section") {
        if (!c.layer) return c.fail("[layer.section] before any [layer]");
        c.layer->hullSections.emplace_back();
        c.sub = ParseCtx::Sub::LayerSection;
        return true;
    }
    if (name == "module") {
        c.doc->cfg.modules.emplace_back();
        c.mod = &c.doc->cfg.modules.back();
        c.sub = ParseCtx::Sub::Module;
        return true;
    }
    if (name == "module.gun")                     { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleGun; return true; }
    if (name == "module.gun.slot")                { if (!c.mod) return c.fail("["+name+"] before [module]"); c.mod->gun.slots.emplace_back(); c.sub = ParseCtx::Sub::ModuleGunSlot; return true; }
    if (name == "module.launcher")                { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleLauncher; return true; }
    if (name == "module.magazine")                { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleMagazine; return true; }
    if (name == "module.magazine.ammo")           { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleMagazineAmmo; return true; }
    if (name == "module.magazine.ammo.warhead")   { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleMagazineWarhead; return true; }
    if (name == "module.ciws")                    { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleCiws; return true; }
    if (name == "module.tank")                    { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleTank; return true; }
    if (name == "module.engine")                  { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleEngine; return true; }
    if (name == "combat")                         { c.sub = ParseCtx::Sub::Combat; return true; }
    if (name == "combat.nuke")                    { c.sub = ParseCtx::Sub::CombatNuke; return true; }
    if (name == "control")                        { c.sub = ParseCtx::Sub::Control; return true; }
    return c.fail("unknown section: [" + name + "]");
}

bool applyField(ParseCtx& c, const std::string& k, const std::string& v) {
    switch (c.sub) {
    case ParseCtx::Sub::Top:                     return applyTop(c, k, v);
    case ParseCtx::Sub::Layer:                   return applyLayer(c, k, v);
    case ParseCtx::Sub::LayerSection:            return applySection(c, k, v);
    case ParseCtx::Sub::Module:                  return applyModule(c, k, v);
    case ParseCtx::Sub::ModuleGun:               return applyModuleGun(c, k, v);
    case ParseCtx::Sub::ModuleGunSlot:           return applyModuleGunSlot(c, k, v);
    case ParseCtx::Sub::ModuleLauncher:          return applyModuleLauncher(c, k, v);
    case ParseCtx::Sub::ModuleMagazine:          return applyModuleMagazine(c, k, v);
    case ParseCtx::Sub::ModuleMagazineAmmo:      return applyModuleMagazineAmmo(c, k, v);
    case ParseCtx::Sub::ModuleMagazineWarhead:   return applyModuleMagazineWarhead(c, k, v);
    case ParseCtx::Sub::ModuleCiws:              return applyModuleCiws(c, k, v);
    case ParseCtx::Sub::ModuleTank:              return applyModuleTank(c, k, v);
    case ParseCtx::Sub::ModuleEngine:            return applyModuleEngine(c, k, v);
    case ParseCtx::Sub::Combat:                  return applyCombat(c, k, v);
    case ParseCtx::Sub::CombatNuke:              return applyCombatNuke(c, k, v);
    case ParseCtx::Sub::Control:                 return applyControl(c, k, v);
    }
    return c.fail("internal: unhandled section");
}

// ════════════════════════════════════════════════════════════
// 载荷-角色守恒检查（解析期跟踪）
// ════════════════════════════════════════════════════════════
// [module.gun] 等载荷节写在 role 不匹配的模块下时，Build 会忽略它，
// 数据静默丢失。故 load 直接报错（带模块 id 定位）。
// ============================================================

// 每模块见过的载荷节位标记（与 role 对照）
enum PayloadSeen : unsigned {
    PAY_GUN      = 1u << 0,
    PAY_SLOT     = 1u << 1,   // [module.gun.slot]
    PAY_LAUNCHER = 1u << 2,
    PAY_MAGAZINE = 1u << 4,
    PAY_AMMO     = 1u << 5,   // [module.magazine.ammo]
    PAY_WARHEAD  = 1u << 6,   // [module.magazine.ammo.warhead]
    PAY_CIWS     = 1u << 7,
    PAY_TANK     = 1u << 8,
    PAY_ENGINE   = 1u << 9,
};

bool checkPayloadRoles(const ShipConfig& cfg,
                       const std::vector<unsigned>& seen, std::string& err) {
    auto label = [](const ShipModule& m) -> std::string {
        return "module '" + std::string(m.id && *m.id ? m.id : "?") + "'";
    };
    for (size_t i = 0; i < cfg.modules.size() && i < seen.size(); ++i) {
        // 该模块见过的载荷节 ↔ role 允许的载荷节
        unsigned s = seen[i];
        if (!s) continue;
        unsigned allowed = 0;
        switch (cfg.modules[i].role) {
        case ModuleRole::Gun:      allowed = PAY_GUN | PAY_SLOT; break;
        case ModuleRole::Launcher: allowed = PAY_LAUNCHER; break;
        case ModuleRole::Magazine: allowed = PAY_MAGAZINE | PAY_AMMO | PAY_WARHEAD; break;
        case ModuleRole::Ciws:     allowed = PAY_CIWS; break;
        case ModuleRole::Tank:     allowed = PAY_TANK; break;
        case ModuleRole::Engine:   allowed = PAY_ENGINE; break;
        default: break;   // Hull / Nozzle 无载荷
        }
        if (s & ~allowed) {
            err = label(cfg.modules[i]) + ": payload section does not match role "
                + std::to_string(static_cast<int>(cfg.modules[i].role))
                + " (data would be ignored by Build)";
            return false;
        }
    }
    return true;
}

bool readFrom(std::istream& f, ShipConfigIO::ShipDocument& out, std::string* err) {
    out.cfg = ShipConfig{};      // 先复位为默认值（未写入字段安全）
    out.strings.clear();

    ParseCtx ctx;
    ctx.doc = &out;

    // 每模块载荷节跟踪（[module] 处 push，载荷节处 OR 位）
    std::vector<unsigned> payloadSeen;
    int curModule = -1;

    std::string line;
    while (std::getline(f, line)) {
        ++ctx.line;
        std::string t = trim(line);
        if (t.empty() || t[0] == '#') continue;

        if (t[0] == '[') {
            size_t close = t.find(']');
            if (close == std::string::npos) { ctx.fail("malformed section header: " + t); break; }
            std::string name = t.substr(1, close - 1);
            if (name == "module") {
                payloadSeen.push_back(0u);
                curModule = static_cast<int>(payloadSeen.size()) - 1;
            } else if (curModule >= 0) {
                unsigned bit = 0;
                if      (name == "module.gun")                     bit = PAY_GUN;
                else if (name == "module.gun.slot")                bit = PAY_SLOT;
                else if (name == "module.launcher")                bit = PAY_LAUNCHER;
                else if (name == "module.magazine")                bit = PAY_MAGAZINE;
                else if (name == "module.magazine.ammo")           bit = PAY_AMMO;
                else if (name == "module.magazine.ammo.warhead")   bit = PAY_WARHEAD;
                else if (name == "module.ciws")                    bit = PAY_CIWS;
                else if (name == "module.tank")                    bit = PAY_TANK;
                else if (name == "module.engine")                  bit = PAY_ENGINE;
                payloadSeen[static_cast<size_t>(curModule)] |= bit;
            }
            if (!handleSection(ctx, name)) break;
            continue;
        }

        size_t eq = t.find('=');
        if (eq == std::string::npos) { ctx.fail("expected 'key = value': " + t); break; }
        std::string key = trim(t.substr(0, eq));
        std::string val = trim(t.substr(eq + 1));
        if (key.empty()) { ctx.fail("empty key"); break; }
        if (!applyField(ctx, key, val)) break;
    }

    if (!ctx.err.empty()) { if (err) *err = ctx.err; return false; }

    // 载荷-角色守恒（见 checkPayloadRoles 注释）
    std::string roleErr;
    if (!checkPayloadRoles(out.cfg, payloadSeen, roleErr)) {
        if (err) *err = roleErr;
        return false;
    }
    return true;
}

}  // namespace

// ════════════════════════════════════════════════════════════
// ShipConfigIO 公开接口
// ════════════════════════════════════════════════════════════

namespace ShipConfigIO {

const Material* materialByName(const char* name) {
    if (!name) return nullptr;
    if (std::strcmp(name, "Steel") == 0)     return &Materials::STEEL;
    if (std::strcmp(name, "Tungsten") == 0)  return &Materials::TUNGSTEN;
    if (std::strcmp(name, "Aluminum") == 0)  return &Materials::ALUMINUM;
    if (std::strcmp(name, "Titanium") == 0)  return &Materials::TITANIUM;
    return nullptr;
}

bool load(ShipDocument& out, const std::string& path, std::string* err) {
    std::ifstream f(path);
    if (!f) { if (err) *err = "cannot open: " + path; return false; }
    return readFrom(f, out, err);
}

// ════════════════════════════════════════════════════════════
// save — cfg → txt（与 load 严格互逆）
// ════════════════════════════════════════════════════════════
// 材料名用 Material.h 的 materialNameStr()（表内材料直接取 name）。
// ============================================================
namespace {

template <size_t N>
std::string enumStr(const EnumEntry (&t)[N], int value) {
    for (const auto& e : t) if (e.value == value) return e.name;
    return "?";  // 越界值：load 会报错，save 侧先兜底
}

}  // namespace

bool save(const ShipConfig& cfg, const std::string& path, std::string* err) {
    std::ofstream f(path);
    if (!f) { if (err) *err = "cannot open for write: " + path; return false; }

    // 值格式化（float 用 %.9g 无损往返）
    auto F = [](float v) { return ValueParse::formatFloat(v); };
    auto I = [](int v) { return std::to_string(v); };
    auto B = [](bool b) { return b ? std::string("true") : std::string("false"); };
    // 字符串：始终带引号写出（支持空格），转义 \\ 与 \"
    auto S = [](const char* s) {
        std::string r = "\"";
        if (s) for (const char* p = s; *p; ++p) {
            if (*p == '\\' || *p == '"') r += '\\';
            r += *p;
        }
        r += '"';
        return r;
    };
    auto C = [](const sf::Color& c) {
        return std::to_string(c.r) + "," + std::to_string(c.g) + "," + std::to_string(c.b);
    };

    f << "# Space STG ship config (written by ShipConfigIO::save)\n";
    f << "version = " << kFormatVersion << "\n";

    // ── 顶层标量 ──
    f << "prefabId = "      << S(cfg.prefabId) << "\n";
    f << "name = "          << S(cfg.name) << "\n";
    f << "baseClass = "     << enumStr(kBaseClass, static_cast<int>(cfg.baseClass)) << "\n";
    f << "structureMass = " << F(cfg.structureMass_kg) << "\n";
    f << "maxAngularVel = " << F(cfg.maxAngularVel_dps) << "\n";
    f << "angularAccel = "  << F(cfg.angularAccel_dps2) << "\n";
    f << "blockWidth = "    << F(cfg.blockWidth_m) << "\n";
    f << "colliderW = "     << F(cfg.colliderW) << "\n";
    f << "colliderH = "     << F(cfg.colliderH) << "\n";
    f << "hasCrew = "       << B(cfg.hasCrew) << "\n";
    f << "crewHP = "        << F(cfg.crewHP) << "\n";
    f << "canTrackTarget = "<< B(cfg.canTrackTarget) << "\n";
    f << "radarRange = "    << F(cfg.radarRange_m) << "\n";
    f << "hasECM = "        << B(cfg.hasECM) << "\n";
    f << "hasDecoy = "      << B(cfg.hasDecoy) << "\n";
    f << "canRepair = "     << B(cfg.canRepair) << "\n";
    f << "forceNoRadar = "  << B(cfg.forceNoRadar) << "\n";
    f << "forceNoECM = "    << B(cfg.forceNoECM) << "\n";

    // ── 船壳层 + 段 ──
    for (const auto& layer : cfg.layers) {
        f << "[layer]\n";
        f << "material = "   << materialNameStr(layer.material) << "\n";
        f << "thickness = "  << F(layer.thickness_m) << "\n";
        f << "reflective = " << B(layer.isReflective) << "\n";
        for (const auto& s : layer.hullSections) {
            f << "[layer.section]\n";
            f << "yStart = "   << F(s.yStart) << "\n";
            f << "yEnd = "     << F(s.yEnd) << "\n";
            f << "wStart = "   << F(s.wStart) << "\n";
            f << "wEnd = "     << F(s.wEnd) << "\n";
            f << "segments = " << I(s.segments) << "\n";
        }
    }

    // ── 模块（★ 只按 role 写出匹配的载荷节 → 保证 payload-role 守恒）──
    for (const auto& m : cfg.modules) {
        const ModuleSpec& g = m.geom;
        f << "[module]\n";
        f << "id = "          << S(m.id) << "\n";
        f << "name = "        << S(g.name) << "\n";
        f << "role = "        << enumStr(kRole, static_cast<int>(m.role)) << "\n";
        f << "shape = "       << enumStr(kShape, static_cast<int>(g.shape)) << "\n";
        f << "cx = "          << F(g.cx) << "\n";
        f << "cy = "          << F(g.cy) << "\n";
        f << "hw = "          << F(g.hw) << "\n";
        f << "hh = "          << F(g.hh) << "\n";
        f << "bottomHW = "    << F(g.bottomHW) << "\n";
        f << "material = "    << materialNameStr(g.material) << "\n";
        f << "thickness = "   << F(g.thickness) << "\n";
        f << "color = "       << C(g.color) << "\n";
        f << "type = "        << enumStr(kModuleType, static_cast<int>(g.type)) << "\n";
        f << "canCookoff = "  << B(m.canCookoff) << "\n";

        switch (m.role) {
        case ModuleRole::Gun: {
            f << "[module.gun]\n";
            f << "cooldown = "   << F(m.gun.cooldown_s) << "\n";
            f << "muzzleDist = " << F(m.gun.muzzleDist_m) << "\n";
            for (const auto& slot : m.gun.slots) {
                const AmmoType& a = slot.ammo;
                f << "[module.gun.slot]\n";
                f << "name = "        << S(a.name) << "\n";
                f << "material = "    << materialNameStr(a.projMaterial) << "\n";
                f << "radius = "      << F(a.projRadius_m) << "\n";
                f << "length = "      << F(a.projLength_m) << "\n";
                f << "speed = "       << F(a.bulletSpeed) << "\n";
                f << "color = "       << C(a.color) << "\n";
                f << "ammoPerShot = " << I(a.ammoPerShot) << "\n";
                f << "tracerWidth = " << F(a.tracerWidth) << "\n";
                f << "capacity = "    << I(slot.capacity) << "\n";
            }
            break;
        }
        case ModuleRole::Launcher: {
            f << "[module.launcher]\n";
            f << "cooldown = " << F(m.launcher.cooldown_s) << "\n";
            break;
        }
        case ModuleRole::Magazine: {
            f << "[module.magazine]\n";
            f << "mission = "       << enumStr(kMission, static_cast<int>(m.magazine.mission)) << "\n";
            f << "canBeamRiding = " << B(m.magazine.canBeamRiding) << "\n";
            f << "capacity = " << I(m.magazine.capacity) << "\n";
            const MissileAmmoType& a = m.magazine.ammo;
            f << "[module.magazine.ammo]\n";
            f << "name = "            << S(a.name) << "\n";
            f << "dryMass = "         << F(a.dryMass_kg) << "\n";
            f << "propellantMass = "  << F(a.propellantMass_kg) << "\n";
            f << "thrust = "          << F(a.thrust_N) << "\n";
            f << "exhaustVelocity = " << F(a.exhaustVelocity_mps) << "\n";
            f << "defaultNavGain = "  << F(a.defaultNavGain) << "\n";
            f << "defaultFuze = "     << enumStr(kFuze, static_cast<int>(a.defaultFuze)) << "\n";
            f << "defaultProxDist = " << F(a.defaultProxDist) << "\n";
            f << "defaultStandoff = " << F(a.defaultStandoff) << "\n";
            f << "bodyMaterial = "    << materialNameStr(a.bodyScheme) << "\n";
            f << "bodyThickness = "   << F(a.bodyThickness) << "\n";
            f << "bodyLength = "      << F(a.bodyLength) << "\n";
            f << "bodyWidth = "       << F(a.bodyWidth) << "\n";
            f << "ammoPerShot = "     << I(a.ammoPerShot) << "\n";
            f << "color = "           << C(a.color) << "\n";
            const WarheadDef& w = a.warheadDef;
            f << "[module.magazine.ammo.warhead]\n";
            f << "kind = "       << enumStr(kWarheadKind, static_cast<int>(w.kind)) << "\n";
            f << "material = "   << materialNameStr(w.material) << "\n";
            f << "radius = "     << F(w.radius_m) << "\n";
            f << "length = "     << F(w.length_m) << "\n";
            f << "yield = "      << F(w.yield_J) << "\n";
            f << "plasmaMass = " << F(w.plasmaMass_kg) << "\n";
            break;
        }
        case ModuleRole::Ciws: {
            const AmmoType& a = m.ciws.ammo;
            f << "[module.ciws]\n";
            f << "cooldown = "    << F(m.ciws.cooldown_s) << "\n";
            f << "closingTime = " << F(m.ciws.closingTime_s) << "\n";
            f << "muzzleDist = "  << F(m.ciws.muzzleDist_m) << "\n";
            f << "capacity = "    << I(m.ciws.capacity) << "\n";
            f << "name = "        << S(a.name) << "\n";
            f << "material = "    << materialNameStr(a.projMaterial) << "\n";
            f << "radius = "      << F(a.projRadius_m) << "\n";
            f << "length = "      << F(a.projLength_m) << "\n";
            f << "speed = "       << F(a.bulletSpeed) << "\n";
            f << "color = "       << C(a.color) << "\n";
            f << "ammoPerShot = " << I(a.ammoPerShot) << "\n";
            f << "tracerWidth = " << F(a.tracerWidth) << "\n";
            break;
        }
        case ModuleRole::Tank: {
            f << "[module.tank]\n";
            f << "fluid = "           << enumStr(kFluid, static_cast<int>(m.tank.fluid)) << "\n";
            f << "capacity = "        << F(m.tank.capacity_kg) << "\n";
            f << "priority = "        << I(m.tank.priority) << "\n";
            f << "reserveFraction = " << F(m.tank.reserveFraction) << "\n";
            break;
        }
        case ModuleRole::Engine: {
            f << "[module.engine]\n";
            f << "type = "            << enumStr(kEngineType, static_cast<int>(m.engine.type)) << "\n";
            f << "reactorVolume = "   << F(m.engine.reactorVolume_m3) << "\n";
            f << "expansionRatio = "  << F(m.engine.expansionRatio) << "\n";
            f << "maxThrust = "       << F(m.engine.maxThrust_N) << "\n";
            f << "exhaustVelocity = " << F(m.engine.exhaustVelocity_mps) << "\n";
            f << "propellantMass = "  << F(m.engine.propellantMass_kg) << "\n";
            break;
        }
        default:
            break;  // Hull / Nozzle 无载荷
        }
    }

    // ── 火控 / 操控 ──
    f << "[combat]\n";
    f << "phi = "               << F(cfg.combat.phi) << "\n";
    f << "ciwsMaxTime = "       << F(cfg.combat.ciwsMaxTime) << "\n";
    f << "asmSalvoCount = "     << I(cfg.combat.asmSalvoCount) << "\n";
    f << "maxBatchesPerShip = " << I(cfg.combat.maxBatchesPerShip) << "\n";
    f << "maxBatchesGlobal = "  << I(cfg.combat.maxBatchesGlobal) << "\n";
    f << "batchSize = "         << I(cfg.combat.batchSize) << "\n";
    f << "[combat.nuke]\n";
    f << "proxDist = "        << F(cfg.combat.nuke.proxDist) << "\n";
    f << "contactStandoff = " << F(cfg.combat.nuke.contactStandoff) << "\n";
    f << "navGain = "         << F(cfg.combat.nuke.navGain) << "\n";

    f << "[control]\n";
    f << "throttleMin = "    << F(cfg.control.throttleMin) << "\n";
    f << "throttleMax = "    << F(cfg.control.throttleMax) << "\n";
    f << "afterburnerMax = " << F(cfg.control.afterburnerMax) << "\n";

    return true;
}

// 候选舰船目录（findShipFile 搜索序）
const char* const kShipDirs[] = {
    "data/ships/",
    "assets/ships/",
    "ships/",
    "../data/ships/",
    "../assets/ships/",
};

std::string findShipFile(const char* prefabId) {
    for (const char* d : kShipDirs) {
        std::string p = std::string(d) + prefabId + ".txt";
        if (std::filesystem::exists(p)) return p;
    }
    return "";
}

}  // namespace ShipConfigIO
