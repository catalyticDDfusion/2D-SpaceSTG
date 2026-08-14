#include "ShipConfigIO.h"
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstring>
#include <charconv>
#include <filesystem>
#include <iostream>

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
//   [module.launcher] / [module.launcher.profile]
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
const EnumEntry kShape[]       = { {"Rect",0}, {"Trap",1} };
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
template <size_t N>
const char* enumName(const EnumEntry (&t)[N], int v) {
    for (const auto& e : t) if (e.value == v) return e.name;
    return nullptr;
}

// ════════════════════════════════════════════════════════════
// 值解析辅助
// ════════════════════════════════════════════════════════════

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool parseFloat(const std::string& s, float& out) {
    float f = 0.f;
    auto res = std::from_chars(s.data(), s.data() + s.size(), f);
    if (res.ec != std::errc() || res.ptr != s.data() + s.size()) return false;
    out = f;
    return true;
}

bool parseInt(const std::string& s, int& out) {
    int i = 0;
    auto res = std::from_chars(s.data(), s.data() + s.size(), i);
    if (res.ec != std::errc() || res.ptr != s.data() + s.size()) return false;
    out = i;
    return true;
}

bool parseBool(const std::string& s, bool& out) {
    if (s == "true"  || s == "1") { out = true;  return true; }
    if (s == "false" || s == "0") { out = false; return true; }
    return false;
}

// 裸 token 或 "带引号字符串"（支持 \" \\ 转义）→ 解码为普通字符串
bool parseString(const std::string& in, std::string& out) {
    if (in.size() >= 2 && in.front() == '"') {
        std::string r;
        for (size_t i = 1; i < in.size(); ++i) {
            if (in[i] == '\\' && i + 1 < in.size()) { r += in[i + 1]; ++i; }
            else if (in[i] == '"') {
                if (i != in.size() - 1) return false;  // 引号必须在末尾
                break;
            }
            else r += in[i];
        }
        out = r;
        return true;
    }
    out = in;   // 裸 token
    return true;
}

bool parseColor(const std::string& s, sf::Color& out) {
    int r = 0, g = 0, b = 0;
    if (std::sscanf(s.c_str(), "%d,%d,%d", &r, &g, &b) != 3) return false;
    out = sf::Color(static_cast<uint8_t>(r), static_cast<uint8_t>(g),
                    static_cast<uint8_t>(b));
    return true;
}

// ════════════════════════════════════════════════════════════
// 写辅助（确定性格式）
// ════════════════════════════════════════════════════════════

void wNum(std::ostream& o, const char* k, float v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.9g", static_cast<double>(v));
    o << k << " = " << buf << "\n";
}
void wInt(std::ostream& o, const char* k, int v) { o << k << " = " << v << "\n"; }
void wBool(std::ostream& o, const char* k, bool v) { o << k << " = " << (v ? "true" : "false") << "\n"; }
void wStr(std::ostream& o, const char* k, const char* v) {
    o << k << " = ";
    if (!v || !*v) { o << "\"\"\n"; return; }
    std::string s(v);
    bool needQuote = s.find_first_of(" \"") != std::string::npos || s.empty();
    if (needQuote) {
        o << '"';
        for (char c : s) {
            if (c == '"' || c == '\\') o << '\\';
            o << c;
        }
        o << '"';
    } else {
        o << s;
    }
    o << "\n";
}
void wColor(std::ostream& o, const char* k, const sf::Color& c) {
    o << k << " = " << static_cast<int>(c.r) << "," << static_cast<int>(c.g)
      << "," << static_cast<int>(c.b) << "\n";
}

// AmmoType（弹种）字段块——[module.gun.slot] 与 [module.ciws] 共用
void writeAmmoType(std::ostream& o, const AmmoType& a) {
    wStr(o, "name", a.name);
    wStr(o, "material", a.projMaterial ? a.projMaterial->name : "Steel");
    wNum(o, "radius", a.projRadius_m);
    wNum(o, "length", a.projLength_m);
    wNum(o, "speed", a.bulletSpeed);
    wColor(o, "color", a.color);
    wInt(o, "ammoPerShot", a.ammoPerShot);
    wNum(o, "tracerWidth", a.tracerWidth);
}

void writeMissileAmmo(std::ostream& o, const MissileAmmoType& a) {
    o << "\n[module.magazine.ammo]\n";
    wStr(o, "name", a.name);
    wNum(o, "dryMass", a.dryMass_kg);
    wNum(o, "propellantMass", a.propellantMass_kg);
    wNum(o, "thrust", a.thrust_N);
    wNum(o, "exhaustVelocity", a.exhaustVelocity_mps);
    wNum(o, "defaultNavGain", a.defaultNavGain);
    o << "defaultFuze = " << enumName(kFuze, static_cast<int>(a.defaultFuze)) << "\n";
    wNum(o, "defaultProxDist", a.defaultProxDist);
    wNum(o, "defaultStandoff", a.defaultStandoff);
    wStr(o, "bodyMaterial", a.bodyScheme ? a.bodyScheme->name : "Aluminum");
    wNum(o, "bodyThickness", a.bodyThickness);
    wNum(o, "bodyLength", a.bodyLength);
    wNum(o, "bodyWidth", a.bodyWidth);
    wInt(o, "ammoPerShot", a.ammoPerShot);
    wColor(o, "color", a.color);

    o << "\n[module.magazine.ammo.warhead]\n";
    const WarheadDef& w = a.warheadDef;
    o << "kind = " << enumName(kWarheadKind, static_cast<int>(w.kind)) << "\n";
    wStr(o, "material", w.material ? w.material->name : "Steel");
    wNum(o, "radius", w.radius_m);
    wNum(o, "length", w.length_m);
    wNum(o, "yield", w.yield_J);
    wNum(o, "plasmaMass", w.plasmaMass_kg);
}

void writeModule(std::ostream& o, const ShipModule& m) {
    const ModuleSpec& g = m.geom;

    o << "\n[module]\n";
    wStr(o, "id", m.id);
    wStr(o, "name", g.name);
    o << "role = " << enumName(kRole, static_cast<int>(m.role)) << "\n";
    o << "shape = " << enumName(kShape, static_cast<int>(g.shape)) << "\n";
    wNum(o, "cx", g.cx);
    wNum(o, "cy", g.cy);
    wNum(o, "hw", g.hw);
    wNum(o, "hh", g.hh);
    wNum(o, "bottomHW", g.bottomHW);
    wStr(o, "material", g.material ? g.material->name : "Steel");
    wNum(o, "thickness", g.thickness);
    wColor(o, "color", g.color);
    o << "type = " << enumName(kModuleType, static_cast<int>(g.type)) << "\n";
    wBool(o, "canCookoff", m.canCookoff);

    switch (m.role) {
    case ModuleRole::Gun: {
        o << "\n[module.gun]\n";
        wNum(o, "cooldown", m.gun.cooldown_s);
        wNum(o, "muzzleDist", m.gun.muzzleDist_m);
        for (const auto& s : m.gun.slots) {
            o << "\n[module.gun.slot]\n";
            writeAmmoType(o, s.ammo);
            wInt(o, "capacity", s.capacity);
        }
        break;
    }
    case ModuleRole::Launcher: {
        o << "\n[module.launcher]\n";
        o << "mission = " << enumName(kMission, static_cast<int>(m.launcher.mission)) << "\n";
        wNum(o, "cooldown", m.launcher.cooldown_s);
        wBool(o, "canBeamRiding", m.launcher.canBeamRiding);
        wStr(o, "magazineModuleId", m.launcher.magazineModuleId);
        o << "\n[module.launcher.profile]\n";
        wNum(o, "navGain", m.launcher.profile.navGain);
        o << "fuze = " << enumName(kFuze, static_cast<int>(m.launcher.profile.fuze)) << "\n";
        wNum(o, "proxDist", m.launcher.profile.proxDist);
        wNum(o, "contactStandoff", m.launcher.profile.contactStandoff);
        wBool(o, "isInterceptor", m.launcher.profile.isInterceptor);
        break;
    }
    case ModuleRole::Magazine: {
        o << "\n[module.magazine]\n";
        wInt(o, "capacity", m.magazine.capacity);
        writeMissileAmmo(o, m.magazine.ammo);
        break;
    }
    case ModuleRole::Ciws: {
        o << "\n[module.ciws]\n";
        wNum(o, "cooldown", m.ciws.cooldown_s);
        wNum(o, "closingTime", m.ciws.closingTime_s);
        wNum(o, "muzzleDist", m.ciws.muzzleDist_m);
        wInt(o, "capacity", m.ciws.capacity);
        writeAmmoType(o, m.ciws.ammo);
        break;
    }
    case ModuleRole::Tank: {
        o << "\n[module.tank]\n";
        o << "fluid = " << enumName(kFluid, static_cast<int>(m.tank.fluid)) << "\n";
        wNum(o, "capacity", m.tank.capacity_kg);
        wInt(o, "priority", m.tank.priority);
        wNum(o, "reserveFraction", m.tank.reserveFraction);
        break;
    }
    case ModuleRole::Engine: {
        o << "\n[module.engine]\n";
        o << "type = " << enumName(kEngineType, static_cast<int>(m.engine.type)) << "\n";
        wNum(o, "reactorVolume", m.engine.reactorVolume_m3);
        wNum(o, "expansionRatio", m.engine.expansionRatio);
        wNum(o, "maxThrust", m.engine.maxThrust_N);
        wNum(o, "exhaustVelocity", m.engine.exhaustVelocity_mps);
        wNum(o, "propellantMass", m.engine.propellantMass_kg);
        break;
    }
    default:
        break;  // Hull / Nozzle：无载荷
    }
}

// ════════════════════════════════════════════════════════════
// 读状态
// ════════════════════════════════════════════════════════════

struct ParseCtx {
    enum class Sub {
        Top, Layer, LayerSection,
        Module, ModuleGun, ModuleGunSlot,
        ModuleLauncher, ModuleLauncherProfile,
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
    if (k == "name")       return setS(c, L.name, v);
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
    if (k == "mission")          { int e; if (!setE(c, e, kMission, v)) return false; l.mission = (LauncherDef::Mission)e; return true; }
    if (k == "cooldown")         return setF(c, l.cooldown_s, v);
    if (k == "canBeamRiding")    return setB(c, l.canBeamRiding, v);
    if (k == "magazineModuleId") return setS(c, l.magazineModuleId, v);
    return c.fail("unknown [module.launcher] key: '" + k + "'");
}

bool applyModuleLauncherProfile(ParseCtx& c, const std::string& k, const std::string& v) {
    LauncherDef::LaunchProfile& p = c.mod->launcher.profile;
    if (k == "navGain")          return setF(c, p.navGain, v);
    if (k == "fuze")             { int e; if (!setE(c, e, kFuze, v)) return false; p.fuze = (FuzeMode)e; return true; }
    if (k == "proxDist")         return setF(c, p.proxDist, v);
    if (k == "contactStandoff")  return setF(c, p.contactStandoff, v);
    if (k == "isInterceptor")    return setB(c, p.isInterceptor, v);
    return c.fail("unknown [module.launcher.profile] key: '" + k + "'");
}

bool applyModuleMagazine(ParseCtx& c, const std::string& k, const std::string& v) {
    if (k == "capacity") return setI(c, c.mod->magazine.capacity, v);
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
    if (name == "module.launcher.profile")        { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleLauncherProfile; return true; }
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
    case ParseCtx::Sub::ModuleLauncherProfile:   return applyModuleLauncherProfile(c, k, v);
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
// 种子舰船（exportPrefabs 用；txt 丢失时的工厂重置源）
// ════════════════════════════════════════════════════════════

const Material* S = &Materials::STEEL;
const Material* T = &Materials::TITANIUM;
const Material* A = &Materials::ALUMINUM;

const MissileAmmoType HVAR_SEED = [] {
    MissileAmmoType a;
    a.name                = "HVAR";
    a.dryMass_kg          = 100.f;
    a.propellantMass_kg   = 200.f;
    a.thrust_N            = 30000.f;
    a.exhaustVelocity_mps = 5000.f;
    a.warheadDef          = { WarheadDef::Kind::Nuclear,
                              &Materials::STEEL, 0.10f, 0.0204f,
                              4.184e13f, 100.f };
    a.defaultNavGain      = 0.5f;
    a.defaultFuze         = FuzeMode::Proximity;
    a.defaultProxDist     = 200.f;
    a.defaultStandoff     = 10.f;
    a.bodyScheme          = &Materials::ALUMINUM;
    a.bodyThickness       = 0.005f;
    a.bodyLength          = 2.0f;
    a.bodyWidth           = 0.2f;
    a.ammoPerShot         = 1;
    a.color               = sf::Color::Yellow;
    return a;
}();

const MissileAmmoType KINETIC_INT_SEED = [] {
    MissileAmmoType a;
    a.name                = "KINETIC_INT";
    a.dryMass_kg          = 100.f;
    a.propellantMass_kg   = 200.f;
    a.thrust_N            = 30000.f;
    a.exhaustVelocity_mps = 6000.f;
    a.warheadDef          = { WarheadDef::Kind::Kinetic,
                              &Materials::STEEL, 0.10f, 0.0204f,
                              0.f, 0.f };
    a.defaultNavGain      = 0.5f;
    a.defaultFuze         = FuzeMode::Contact;
    a.defaultProxDist     = 50.f;
    a.defaultStandoff     = 5.f;
    a.bodyScheme          = &Materials::ALUMINUM;
    a.bodyThickness       = 0.003f;
    a.bodyLength          = 2.0f;
    a.bodyWidth           = 0.2f;
    a.ammoPerShot         = 1;
    a.color               = sf::Color::Cyan;
    return a;
}();

const AmmoType CIWS_AMMO = {
    "CIWS", &Materials::STEEL, 0.01f, 0.204f,
    2000.f, sf::Color::Yellow, 1, 4.f
};

ShipConfig buildPlayerStandard() {
    ShipConfig cfg;
    cfg.name            = "Standard Cruiser";
    cfg.prefabId        = "player_standard";
    cfg.baseClass       = ShipConfig::BaseClass::Body;
    cfg.structureMass_kg = 0.f;
    cfg.maxAngularVel_dps = 240.f;
    cfg.angularAccel_dps2 = 360.f;
    cfg.blockWidth_m    = 0.01f;
    cfg.colliderW       = 9.f;
    cfg.colliderH       = 19.f;

    cfg.hasCrew = true;
    cfg.crewHP  = 100.f;

    cfg.layers = {
        { "惠盾", S, 0.02f, true, {
            {   -35,   -27,    0,    7,   5 },
            {   -27,   -10,    7,   10,   6 },
            {   -10,    12,   10,   10,   9 },
            {    12,    17,   10,   13,   5 },
            {    17,    27,   13,   13,   4 },
            {    27,    34,   13,    9,   2 },
        }},
        { "主装甲", S, 0.1f, true, {
            {   -33,   -26,    0,    6,   5 },
            {   -26,    -9,    6,    8,   6 },
            {    -9,    11,    8,    8,   9 },
            {    11,    17,    8,   11,   5 },
            {    17,    26,   11,   11,   4 },
            {    26,    33,   11,    7,   2 },
        }},
    };

    cfg.modules = {
        ShipModule::Gun("main_gun",
            { "MainGun", ModuleShape::Rect, 0, -23, 2, 3, 0, S, 0.06f,
              sf::Color(255,160,40), ModuleType::Attack },
            { 0.05f, 0.f, {
                { {"AP", S, 0.04f, 0.0255f, 20000.f, sf::Color{255,240,100}}, 10000 }
            }}),

        ShipModule::Ciws("ciws_l",
            { "CIWS_L", ModuleShape::Rect, -3, 18, 1, 1, 0, A, 0.02f,
              sf::Color(100,255,100), ModuleType::Attack },
            { 0.01f, 4.f, 25.f, CIWS_AMMO, 5000 }),
        ShipModule::Ciws("ciws_r",
            { "CIWS_R", ModuleShape::Rect, 3, 18, 1, 1, 0, A, 0.02f,
              sf::Color(100,255,100), ModuleType::Attack },
            { 0.01f, 4.f, 25.f, CIWS_AMMO, 5000 }),

        ShipModule::Hull("crew",
            { "Crew", ModuleShape::Rect, 0, -16, 2, 4, 0, T, 0.08f,
              sf::Color(80,180,255), ModuleType::Crew }),

        ShipModule::Tank("deut_tank",
            { "DeutTank", ModuleShape::Rect, 0, 13, 2, 2, 0, S, 0.005f,
              sf::Color(80,220,220), ModuleType::PowerStorage },
            { FluidType::Deut, 6702.f, 0, 0.1f }),
        ShipModule::Tank("h2o_tank",
            { "H2OTank", ModuleShape::Rect, 0, -4, 3, 7, 0, A, 0.003f,
              sf::Color(200,200,220), ModuleType::Propulsion },
            { FluidType::H2O, 339292.f, 0, 0.1f }),

        ShipModule::Engine("reactor",
            { "Reactor", ModuleShape::Rect, 0, 24, 4, 4, 0, T, 0.1f,
              sf::Color(200,100,200), ModuleType::PowerGen },
            { EngineDef::Type::Fusion, 268.f, 50.f, 0.f, 0.f, 0.f }),

        ShipModule::Nozzle("nozzle",
            { "Nozzle", ModuleShape::Trap, 0, 31, 1, 2, 2, S, 0.03f,
              sf::Color(160,160,160), ModuleType::Propulsion }),

        ShipModule::Launcher("launcher_asm",
            { "Launcher_ASM", ModuleShape::Rect, 0, -8, 2, 3, 0, S, 0.05f,
              sf::Color(255,200,120), ModuleType::Attack },
            { LauncherDef::Mission::AntiShip, 0.05f, true, "mag_asm",
              { 0.5f, FuzeMode::Proximity, 200.f, 10.f, false } }),
        ShipModule::Magazine("mag_asm",
            { "Mag_ASM", ModuleShape::Rect, 0, -3, 1, 2, 0, A, 0.02f,
              sf::Color(120,220,220), ModuleType::Ammo },
            { HVAR_SEED, 12 }),

        ShipModule::Launcher("launcher_int",
            { "Launcher_Int", ModuleShape::Rect, -4, 9, 1, 2, 0, S, 0.05f,
              sf::Color(120,200,255), ModuleType::Attack },
            { LauncherDef::Mission::Interceptor, 0.05f, false, "mag_int",
              { 0.5f, FuzeMode::Contact, 50.f, 5.f, true } }),
        ShipModule::Magazine("mag_int",
            { "Mag_Int", ModuleShape::Rect, 4, 9, 1, 2, 0, A, 0.02f,
              sf::Color(160,180,255), ModuleType::Ammo },
            { KINETIC_INT_SEED, 24 }),
    };

    return cfg;
}

ShipConfig buildEnemyStandard() {
    ShipConfig cfg;
    cfg.name            = "Enemy Fighter";
    cfg.prefabId        = "enemy_standard";
    cfg.baseClass       = ShipConfig::BaseClass::Rocket;
    cfg.structureMass_kg = 0.f;
    cfg.maxAngularVel_dps = 240.f;
    cfg.angularAccel_dps2 = 360.f;
    cfg.blockWidth_m    = 0.1f;
    cfg.colliderW       = 40.f;
    cfg.colliderH       = 40.f;

    cfg.layers = {
        { "惠盾", S, 0.02f, false, {
            { -54, -33,  0, 21, 4 },
            { -33,  22, 21, 26, 5 },
            {  22,  53, 26, 17, 3 },
        }},
        { "主装甲", S, 0.1f, false, {
            { -50, -30,  0, 18, 4 },
            { -30,  20, 18, 22, 5 },
            {  20,  50, 22, 14, 3 },
        }},
    };

    cfg.modules = {
        ShipModule::Gun("main_gun",
            { "MainGun", ModuleShape::Rect, 0, -35, 5, 6, 0, S, 0.05f,
              sf::Color(255,160,40), ModuleType::Attack },
            { 0.05f, 0.f, {
                { {"AP", S, 0.03f, 0.0453f, 3500.f, sf::Color::Red}, 9999 }
            }}),

        ShipModule::Ciws("ciws",
            { "CIWS", ModuleShape::Rect, 18, 10, 5, 5, 0, A, 0.02f,
              sf::Color(100,255,100), ModuleType::Attack },
            { 0.03f, 2.f, 25.f, CIWS_AMMO, 9999 }),

        ShipModule::Hull("propellant_tank",
            { "PropellantTank", ModuleShape::Rect, 0, 20, 6, 8, 0, S, 0.005f,
              sf::Color(80,220,220), ModuleType::PowerStorage }),

        ShipModule::Nozzle("nozzle",
            { "Nozzle", ModuleShape::Trap, 0, 47, 4, 6, 6, S, 0.03f,
              sf::Color(160,160,160), ModuleType::Propulsion }),

        ShipModule::Engine("engine",
            { "Engine", ModuleShape::Rect, -15, 32, 6, 8, 0, T, 0.08f,
              sf::Color(200,100,200), ModuleType::PowerGen },
            { EngineDef::Type::Chemical, 0.f, 0.f,
              16000000.f, 3000.f, 800000.f }),

        ShipModule::Launcher("launcher_asm",
            { "Launcher_ASM", ModuleShape::Rect, 0, -15, 6, 8, 0, S, 0.05f,
              sf::Color(255,200,120), ModuleType::Attack },
            { LauncherDef::Mission::AntiShip, 10.f, false, "mag_asm",
              { 0.5f, FuzeMode::Proximity, 200.f, 10.f, false } }),
        ShipModule::Magazine("mag_asm",
            { "Mag_ASM", ModuleShape::Rect, -15, 0, 5, 6, 0, A, 0.02f,
              sf::Color(120,220,220), ModuleType::Ammo },
            { HVAR_SEED, 9999 }),

        ShipModule::Launcher("launcher_int",
            { "Launcher_Int", ModuleShape::Rect, 15, 0, 5, 6, 0, S, 0.05f,
              sf::Color(120,200,255), ModuleType::Attack },
            { LauncherDef::Mission::Interceptor, 0.3f, false, "mag_int",
              { 0.5f, FuzeMode::Contact, 50.f, 5.f, true } }),
        ShipModule::Magazine("mag_int",
            { "Mag_Int", ModuleShape::Rect, 15, 22, 5, 6, 0, A, 0.02f,
              sf::Color(160,180,255), ModuleType::Ammo },
            { KINETIC_INT_SEED, 9999 }),
    };

    return cfg;
}

// ════════════════════════════════════════════════════════════
// 流式读写核心（save/load 的文件包装 + cloneShip 的内存往返共用）
// ════════════════════════════════════════════════════════════

bool writeTo(std::ostream& o, const ShipConfig& cfg, std::string* err) {
    (void)err;
    o << "# " << (cfg.name ? cfg.name : "Unnamed")
      << " (" << (cfg.prefabId ? cfg.prefabId : "?") << ") — Space STG 舰船配置\n";
    o << "# 由 ShipConfigIO::save 生成；可手写编辑或由编辑器导出。\n";

    wStr(o, "prefabId", cfg.prefabId);
    wStr(o, "name", cfg.name);
    o << "baseClass = " << enumName(kBaseClass, static_cast<int>(cfg.baseClass)) << "\n";
    wNum(o, "structureMass", cfg.structureMass_kg);
    wNum(o, "maxAngularVel", cfg.maxAngularVel_dps);
    wNum(o, "angularAccel", cfg.angularAccel_dps2);
    wNum(o, "blockWidth", cfg.blockWidth_m);
    wNum(o, "colliderW", cfg.colliderW);
    wNum(o, "colliderH", cfg.colliderH);
    wBool(o, "hasCrew", cfg.hasCrew);
    wNum(o, "crewHP", cfg.crewHP);
    wBool(o, "canTrackTarget", cfg.canTrackTarget);
    wNum(o, "radarRange", cfg.radarRange_m);
    wBool(o, "hasECM", cfg.hasECM);
    wBool(o, "hasDecoy", cfg.hasDecoy);
    wBool(o, "canRepair", cfg.canRepair);
    wBool(o, "forceNoRadar", cfg.forceNoRadar);
    wBool(o, "forceNoECM", cfg.forceNoECM);

    for (const auto& L : cfg.layers) {
        o << "\n[layer]\n";
        wStr(o, "name", L.name);
        wStr(o, "material", L.material ? L.material->name : "Steel");
        wNum(o, "thickness", L.thickness_m);
        wBool(o, "reflective", L.isReflective);
        for (const auto& s : L.hullSections) {
            o << "[layer.section]\n";
            wNum(o, "yStart", s.yStart);
            wNum(o, "yEnd", s.yEnd);
            wNum(o, "wStart", s.wStart);
            wNum(o, "wEnd", s.wEnd);
            wInt(o, "segments", s.segments);
        }
    }

    for (const auto& m : cfg.modules) writeModule(o, m);

    o << "\n[combat]\n";
    wNum(o, "phi", cfg.combat.phi);
    wNum(o, "ciwsMaxTime", cfg.combat.ciwsMaxTime);
    wInt(o, "asmSalvoCount", cfg.combat.asmSalvoCount);
    wInt(o, "maxBatchesPerShip", cfg.combat.maxBatchesPerShip);
    wInt(o, "maxBatchesGlobal", cfg.combat.maxBatchesGlobal);
    wInt(o, "batchSize", cfg.combat.batchSize);
    o << "\n[combat.nuke]\n";
    wNum(o, "proxDist", cfg.combat.nuke.proxDist);
    wNum(o, "contactStandoff", cfg.combat.nuke.contactStandoff);
    wNum(o, "navGain", cfg.combat.nuke.navGain);
    o << "\n[control]\n";
    wNum(o, "throttleMin", cfg.control.throttleMin);
    wNum(o, "throttleMax", cfg.control.throttleMax);
    wNum(o, "afterburnerMax", cfg.control.afterburnerMax);

    return true;
}

bool readFrom(std::istream& f, ShipConfigIO::ShipDocument& out, std::string* err) {
    out.cfg = ShipConfig{};      // 先复位为默认值（未写入字段安全）
    out.strings.clear();

    ParseCtx ctx;
    ctx.doc = &out;

    std::string line;
    while (std::getline(f, line)) {
        ++ctx.line;
        std::string t = trim(line);
        if (t.empty() || t[0] == '#') continue;

        if (t[0] == '[') {
            size_t close = t.find(']');
            if (close == std::string::npos) { ctx.fail("malformed section header: " + t); break; }
            if (!handleSection(ctx, t.substr(1, close - 1))) break;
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
    return true;
}

// 枚举表 → 选项列表（编辑器下拉用）
template <size_t N>
ShipConfigIO::OptionList toOptions(const EnumEntry (&t)[N]) {
    ShipConfigIO::OptionList v;
    v.reserve(N);
    for (const auto& e : t) v.emplace_back(e.name, e.value);
    return v;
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

bool save(const ShipConfig& cfg, const std::string& path, std::string* err) {
    std::ofstream o(path, std::ios::out | std::ios::trunc);
    if (!o) { if (err) *err = "cannot open for write: " + path; return false; }
    o.imbue(std::locale::classic());
    return writeTo(o, cfg, err);
}

bool load(ShipDocument& out, const std::string& path, std::string* err) {
    std::ifstream f(path);
    if (!f) { if (err) *err = "cannot open: " + path; return false; }
    return readFrom(f, out, err);
}

std::string findShipDir() {
    static const char* dirs[] = {
        "data/ships/",
        "assets/ships/",
        "ships/",
        "../data/ships/",
        "../assets/ships/",
    };
    for (const char* d : dirs)
        if (std::filesystem::is_directory(d)) return d;
    return "data/ships/";
}

std::string findShipFile(const char* prefabId) {
    static const char* dirs[] = {
        "data/ships/",
        "assets/ships/",
        "ships/",
        "../data/ships/",
        "../assets/ships/",
    };
    for (const char* d : dirs) {
        std::string p = std::string(d) + prefabId + ".txt";
        if (std::filesystem::exists(p)) return p;
    }
    return "";
}

bool exportPrefabs(const std::string& dir, std::string* err) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) { if (err) *err = "cannot create dir: " + dir + " (" + ec.message() + ")"; return false; }

    bool ok = true;
    std::string e;
    ShipConfig p = buildPlayerStandard();
    ShipConfig n = buildEnemyStandard();
    if (!save(p, dir + "/player_standard.txt", &e)) { if (err) *err = e; ok = false; }
    if (!save(n, dir + "/enemy_standard.txt", &e))  { if (err) *err = e; ok = false; }
    return ok;
}

// ════════════════════════════════════════════════════════════
// 编辑器扩展：选项表 + 字符串驻留 + 深拷贝
// ════════════════════════════════════════════════════════════

OptionList baseClassOptions()   { return toOptions(kBaseClass); }
OptionList moduleRoleOptions()  { return toOptions(kRole); }
OptionList moduleShapeOptions() { return toOptions(kShape); }
OptionList moduleTypeOptions()  { return toOptions(kModuleType); }
OptionList engineTypeOptions()  { return toOptions(kEngineType); }
OptionList warheadKindOptions() { return toOptions(kWarheadKind); }
OptionList fuzeOptions()        { return toOptions(kFuze); }
OptionList fluidOptions()       { return toOptions(kFluid); }
OptionList missionOptions()     { return toOptions(kMission); }

std::vector<std::string> materialOptions() {
    return { "Steel", "Tungsten", "Aluminum", "Titanium" };
}

const char* intern(ShipDocument& doc, const std::string& s) {
    return doc.strings.emplace_back(s).c_str();
}

ShipDocument cloneShip(const ShipConfig& cfg) {
    ShipDocument out;
    std::stringstream ss;
    writeTo(ss, cfg, nullptr);
    ss.clear();
    ss.seekg(0);
    readFrom(ss, out, nullptr);
    return out;
}

}  // namespace ShipConfigIO
