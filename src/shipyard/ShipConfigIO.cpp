#include "ShipConfigIO.h"
#include "MissileRegistry.h"
#include "ModuleRegistry.h"
#include "ValueParse.h"
#include <fstream>
#include <cstring>
#include <filesystem>

// ════════════════════════════════════════════════════════════
// 格式版本（D3）：save 写出 version = N，load 接受任意 ≤ 当前版本。
// 字段改名/新增需要旧文件迁移时，在此递增并按版本分支处理。
// ════════════════════════════════════════════════════════════
namespace {
constexpr int kFormatVersion = 8;
// v8: 弹头改硬编码表 + 名字引用 —— [module.gun.slot] 新增 warhead = "名字"；
//     删 [module.gun.slot.warhead] 子节、burstHeight 键、[missile.warhead] 子节
//     （弹头参数不再落盘，见 contract/WarheadDef.h 的 Warheads 表）。
// v7: [module] 新增 id —— 稳定挂载引用键 / 定义文件名主干；name 退化为可自由编辑的显示标签。
//     旧文件缺 id 时由 ModuleRegistry 回填文件名主干（挂载引用一字不改）。
// v6: 舰船文件模块改挂载格式 —— [mount] = 模块名 + 实例参数（位置/朝向/射界/初始备弹/长宽），
//     固有属性来自 data/modules/*.txt 的 [module] 定义（ModuleRegistry::resolve）。
// v5: 模块新增 rotation(安装朝向, 0=舰首/顺时针); 旧文件缺省 0 兼容
// v4: 段数改为程序推导(armorSegmentLen), 移除逐段 segments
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
//   float/int  → C 十进制（float 用 %.4g = 4 位有效数字，见 ValueParse::formatFloat）
//   bool       → true / false
//   string     → 裸 token 或 "带引号字符串"（支持 \" \\ 转义）
//   color      → r,g,b（0-255）
//   enum       → 裸 token 查枚举表
//   material   → 裸 token 查材料表（Steel/Tungsten/Aluminum/Titanium）
//
// 节表（详见 ShipConfig.h 各 struct）：
//   [layer] / [layer.section]
//   [mount] / [mount.slot]        舰船文件：模块挂载（名 + 实例参数）
//   [module] / [module.gun] / [module.gun.slot]
//   [module.launcher]
//   [module.magazine] / [module.magazine.slot]
//   [module.ciws] / [module.tank] / [module.engine] / [module.rcs]
//   [combat] / [control]
// 顶层标量直接写在文件根部（无名节）。
// ★ [module] 系列 = 模块定义（data/modules/*.txt 用，固有属性）；
//   [mount] 系列 = 舰船挂载实例（位置/朝向/射界/初始备弹/长宽），固有属性由
//   ModuleRegistry::resolve 从定义拷贝补齐。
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
                                   {"Ciws",4}, {"Tank",5}, {"Engine",6}, {"Nozzle",7},
                                   {"Rcs",8} };
const EnumEntry kEngineType[]  = { {"None",0}, {"Fusion",1}, {"Chemical",2} };
const EnumEntry kFluid[]       = { {"Deut",0}, {"H2O",1} };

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
        Mount, MountSlot,
        Module, ModuleGun, ModuleGunSlot,
        ModuleLauncher,
        ModuleMagazine, ModuleMagazineSlot,
        ModuleCiws, ModuleTank, ModuleEngine, ModuleRcs,
        Combat, Control
    };

    ShipConfigIO::ShipDocument* doc = nullptr;
    HullLayerDef* layer = nullptr;
    ShipModule*  mod = nullptr;
    std::vector<ModuleMount>* mounts = nullptr;   // [mount] 累积（resolve 用）
    ModuleMount* mount = nullptr;                 // 当前 [mount]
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
    if (k == "reactionWheelTorque") return setF(c, s.reactionWheelTorque_Nm, v);
    if (k == "hasCrew")        return setB(c, s.hasCrew, v);
    if (k == "crewHP")         return setF(c, s.crewHP, v);
    if (k == "canTrackTarget") return setB(c, s.canTrackTarget, v);
    if (k == "radarRange")     return setF(c, s.radarRange_m, v);
    if (k == "hasECM")         return setB(c, s.hasECM, v);
    if (k == "hasDecoy")       return setB(c, s.hasDecoy, v);
    if (k == "canRepair")      return setB(c, s.canRepair, v);
    if (k == "forceNoRadar")   return setB(c, s.forceNoRadar, v);
    if (k == "forceNoECM")     return setB(c, s.forceNoECM, v);
    // 反射层整船开关（对所有船壳层生效）：REF_on / REF_off
    if (k == "reflective") {
        if (v == "REF_on") { s.isReflective = true;  return true; }
        if (v == "REF_off") { s.isReflective = false; return true; }
        return c.fail("bad reflective value: '" + v + "' (REF_on / REF_off)");
    }
    return c.fail("unknown top-level key: '" + k + "'");
}

bool applyLayer(ParseCtx& c, const std::string& k, const std::string& v) {
    HullLayerDef& L = *c.layer;
    if (k == "material")   return setM(c, L.material, v);
    if (k == "thickness")  return setF(c, L.thickness_m, v);
    if (k == "reflective") return true;  // 兼容 v2 旧文件：逐层 reflective 已废弃，忽略（现为整船开关）
    return c.fail("unknown [layer] key: '" + k + "'");
}

bool applySection(ParseCtx& c, const std::string& k, const std::string& v) {
    HullSection& s = c.layer->hullSections.back();
    if (k == "yStart")   return setF(c, s.yStart, v);
    if (k == "yEnd")     return setF(c, s.yEnd, v);
    if (k == "wStart")   return setF(c, s.wStart, v);
    if (k == "wEnd")     return setF(c, s.wEnd, v);
    if (k == "segments") return true;  // 兼容 v3 旧文件：segments 已废弃（BuildHull 程序推导），忽略
    return c.fail("unknown [layer.section] key: '" + k + "'");
}

bool applyModule(ParseCtx& c, const std::string& k, const std::string& v) {
    ShipModule& m = *c.mod;
    ModuleSpec& g = m.geom;
    if (k == "id")         return setS(c, g.id, v);   // 稳定引用键（v7）；空则回退文件名主干
    if (k == "name")       return setS(c, g.name, v);
    if (k == "role")       { int e; if (!setE(c, e, kRole, v)) return false; m.role = (ModuleRole)e; return true; }
    if (k == "shape")      { int e; if (!setE(c, e, kShape, v)) return false; g.shape = (ModuleShape)e; return true; }
    if (k == "cx")         return setF(c, g.cx, v);
    if (k == "cy")         return setF(c, g.cy, v);
    if (k == "rotation")   return setF(c, g.rotation_deg, v);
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

// ── [mount] — 舰船文件里的模块挂载实例（固有属性来自模块定义）──
// 允许的实例参数按角色不同：位置/朝向恒有；射界(Gun/Ciws)、长宽(Tank)；
// 初始备弹与弹种+数量在 [mount.slot]。
bool applyMount(ParseCtx& c, const std::string& k, const std::string& v) {
    ModuleMount& mt = *c.mount;
    if (k == "module") {
        std::string mid;
        if (!parseString(v, mid)) return c.fail("bad module id: '" + v + "'");
        const ShipModule* def = ModuleRegistry::get(mid.c_str());
        if (!def) return c.fail("unknown module definition: '" + mid + "'");
        mt.defId = mid;
        mt.role  = def->role;      // [mount.slot] 的语义据此分发
        return true;
    }
    if (k == "cx")       return setF(c, mt.cx, v);
    if (k == "cy")       return setF(c, mt.cy, v);
    if (k == "rotation") return setF(c, mt.rotation_deg, v);
    if (k == "arcStart") { if (!setF(c, mt.arcStart_deg, v)) return false; mt.hasArc = true; return true; }
    if (k == "arcEnd")   { if (!setF(c, mt.arcEnd_deg, v))   return false; mt.hasArc = true; return true; }
    if (k == "hw")       { if (!setF(c, mt.hw, v)) return false; mt.hasSize = true; return true; }
    if (k == "hh")       { if (!setF(c, mt.hh, v)) return false; mt.hasSize = true; return true; }
    // 储罐并排个数（1 = 单罐；>1 = 一整排，装配期展开成 rack 个独立罐）
    if (k == "rack") {
        int n;
        if (!parseInt(v, n)) return c.fail("bad rack count: '" + v + "'");
        if (n < 1 || n > kTankRackMax)
            return c.fail("rack count must be 1.." + std::to_string(kTankRackMax));
        mt.rack = n;
        return true;
    }
    return c.fail("unknown [mount] key: '" + k + "'");
}

// ── [mount.slot] — 按角色分发：弹架 = 弹种+数量(+槽级参数)；炮/近防 = 初始备弹 ──
bool applyMountSlot(ParseCtx& c, const std::string& k, const std::string& v) {
    ModuleMount& mt = *c.mount;
    if (mt.role == ModuleRole::Magazine) {
        if (mt.mslots.empty()) return c.fail("[mount.slot] without slot");
        ModuleMount::MSlot& s = mt.mslots.back();
        if (k == "missile") {
            std::string id;
            if (!parseString(v, id)) return c.fail("bad missile id: '" + v + "'");
            s.missileId = id;
            return true;
        }
        if (k == "count")           { int n; if (!parseInt(v, n)) return c.fail("bad count: '" + v + "'"); s.count = n; return true; }
        return c.fail("unknown [mount.slot] key: '" + k + "'");
    }
    // Gun / Ciws：每个 [mount.slot] = 定义里对应序号的弹种槽，值 = 初始备弹（-1 = 满弹）
    if (k == "ammo") {
        int n; if (!parseInt(v, n)) return c.fail("bad ammo: '" + v + "'");
        mt.ammo.push_back(n);
        return true;
    }
    return c.fail("unknown [mount.slot] key: '" + k + "'");
}

bool applyModuleGun(ParseCtx& c, const std::string& k, const std::string& v) {
    GunDef& g = c.mod->gun;
    if (k == "cooldown")   return setF(c, g.cooldown_s, v);
    if (k == "rotSpeed")       return setF(c, g.rotSpeed_dps, v);
    if (k == "barrelLength")   return setF(c, g.barrelLength_m, v);
    if (k == "barrelRadius")   return setF(c, g.barrelRadius_m, v);
    if (k == "firingArcStart") return setF(c, g.firingArcStart_deg, v);
    if (k == "firingArcEnd")   return setF(c, g.firingArcEnd_deg, v);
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
    if (k == "spreadParallel") return setF(c, a.spreadParallel, v);
    if (k == "spreadPerp")     return setF(c, a.spreadPerp, v);
    if (k == "color")      return setC(c, a.color, v);
    if (k == "ammoPerShot")return setI(c, a.ammoPerShot, v);
    if (k == "tracerWidth")return setF(c, a.tracerWidth, v);
    // 弹头：按【名字】引用硬编码表（Warheads）。不写此键 = 无弹头（纯穿甲弹）。
    if (k == "warhead") {
        std::string nm;
        if (!parseString(v, nm)) return c.fail("bad warhead name: '" + v + "'");
        const WarheadDef* w = Warheads::byName(nm.c_str());
        if (!w) return c.fail("unknown warhead: '" + nm + "'");
        a.warheadId = c.intern(w->name);   // 与 cfg 其余 const char* 同口径：指向文档串池
        return true;
    }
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
    if (k == "canBeamRiding")   return setB(c, m.canBeamRiding, v);
    // 候选弹种清单（逗号分隔的引号 id 列表）：挂载实例的弹种只能从中选
    if (k == "candidates") {
        size_t pos = 0;
        while (pos <= v.size()) {
            const size_t comma = v.find(',', pos);
            const std::string tok = trim(v.substr(pos, comma == std::string::npos
                                                        ? std::string::npos : comma - pos));
            if (!tok.empty()) {
                std::string id;
                if (!parseString(tok, id)) return c.fail("bad candidate missile id: '" + tok + "'");
                if (!MissileRegistry::get(id.c_str()))
                    return c.fail("unknown candidate missile id: '" + id + "'");
                m.candidates.push_back(c.intern(id));
            }
            if (comma == std::string::npos) break;
            pos = comma + 1;
        }
        return true;
    }
    return c.fail("unknown [module.magazine] key: '" + k + "'");
}

// [module.magazine.slot] — 弹架槽：引用全局导弹 id + 装 n 枚
// 解析时从 MissileRegistry 解析出可选/拷贝；missileId 驻留舰船池。
bool applyModuleMagazineSlot(ParseCtx& c, const std::string& k, const std::string& v) {
    MagazineDef::Slot& s = c.mod->magazine.slots.back();
    if (k == "missile") {
        std::string id;
        if (!parseString(v, id)) return c.fail("bad missile id: '" + v + "'");
        const MissileAmmoType* def = MissileRegistry::get(id.c_str());
        if (!def) return c.fail("unknown missile type id: '" + id + "'");
        s.missileId = c.intern(id);
        s.ammo      = *def;                        // 弹种拷贝（含弹头名，参数在 Warheads 表）
        return true;
    }
    if (k == "count") {
        int n; if (!parseInt(v, n)) return c.fail("bad count: '" + v + "'");
        s.count = std::max(0, n);
        return true;
    }
    return c.fail("unknown [module.magazine.slot] key: '" + k + "'");
}

bool applyModuleCiws(ParseCtx& c, const std::string& k, const std::string& v) {
    CiwsDef& ci = c.mod->ciws;
    AmmoType& a = ci.ammo;
    if (k == "cooldown")    return setF(c, ci.cooldown_s, v);
    if (k == "closingTime") return setF(c, ci.closingTime_s, v);
    if (k == "rotSpeed")        return setF(c, ci.rotSpeed_dps, v);
    if (k == "barrelLength")    return setF(c, ci.barrelLength_m, v);
    if (k == "barrelRadius")    return setF(c, ci.barrelRadius_m, v);
    if (k == "firingArcStart")  return setF(c, ci.firingArcStart_deg, v);
    if (k == "firingArcEnd")    return setF(c, ci.firingArcEnd_deg, v);
    if (k == "capacity")    return setI(c, ci.capacity, v);
    if (k == "name")        return setS(c, a.name, v);
    if (k == "material")    return setM(c, a.projMaterial, v);
    if (k == "radius")      return setF(c, a.projRadius_m, v);
    if (k == "length")      return setF(c, a.projLength_m, v);
    if (k == "speed")       return setF(c, a.bulletSpeed, v);
    if (k == "spreadParallel") return setF(c, a.spreadParallel, v);
    if (k == "spreadPerp")     return setF(c, a.spreadPerp, v);
    if (k == "color")       return setC(c, a.color, v);
    if (k == "ammoPerShot") return setI(c, a.ammoPerShot, v);
    if (k == "tracerWidth") return setF(c, a.tracerWidth, v);
    return c.fail("unknown [module.ciws] key: '" + k + "'");
}

bool applyModuleTank(ParseCtx& c, const std::string& k, const std::string& v) {
    TankDef& t = c.mod->tank;
    if (k == "fluid")          { int e; if (!setE(c, e, kFluid, v)) return false; t.fluid = (FluidType)e; return true; }
    if (k == "priority")       return setI(c, t.priority, v);
    if (k == "reserveFraction")return setF(c, t.reserveFraction, v);
    return c.fail("unknown [module.tank] key: '" + k + "'");
}

bool applyModuleEngine(ParseCtx& c, const std::string& k, const std::string& v) {
    EngineDef& e = c.mod->engine;
    if (k == "type")           { int e2; if (!setE(c, e2, kEngineType, v)) return false; e.type = (EngineDef::Type)e2; return true; }
    if (k == "expansionRatio") return setF(c, e.expansionRatio, v);
    if (k == "maxThrust")      return setF(c, e.maxThrust_N, v);
    if (k == "exhaustVelocity")return setF(c, e.exhaustVelocity_mps, v);
    if (k == "gimbalRate")    return setF(c, e.gimbalRate_dps, v);
    if (k == "gimbalLimit")   return setF(c, e.gimbalLimit_deg, v);
    return c.fail("unknown [module.engine] key: '" + k + "'");
}

// [module.rcs] — 姿控喷口：几何/旋转 + 单口推力/排气速度/工质/喷口数量
bool applyModuleRcs(ParseCtx& c, const std::string& k, const std::string& v) {
    RcsDef& r = c.mod->rcs;
    if (k == "thrustPerNozzle") return setF(c, r.thrustPerNozzle_N, v);
    if (k == "exhaustVelocity") return setF(c, r.exhaustVelocity_mps, v);
    if (k == "fluid")           { int e; if (!setE(c, e, kFluid, v)) return false; r.fluid = (FluidType)e; return true; }
    if (k == "nozzleCount") {
        if (!setI(c, r.nozzleCount, v)) return false;
        r.nozzleCount = std::clamp(r.nozzleCount, 1, 3);   // 只有 1/2/3 三种摆法
        return true;
    }
    return c.fail("unknown [module.rcs] key: '" + k + "'");
}

bool applyCombat(ParseCtx& c, const std::string& k, const std::string& v) {
    CombatDef& cd = c.doc->cfg.combat;
    if (k == "phi")                return setF(c, cd.phi, v);
    if (k == "ciwsMaxTime")        return setF(c, cd.ciwsMaxTime, v);
    if (k == "interceptorMinRange_m") return setF(c, cd.interceptorMinRange_m, v);
    if (k == "gunAlignTolerance_deg") return setF(c, cd.gunAlignTolerance_deg, v);
    if (k == "asmSalvoCount")      return setI(c, cd.asmSalvoCount, v);
    if (k == "maxBatchesPerShip")  return setI(c, cd.maxBatchesPerShip, v);
    if (k == "maxBatchesGlobal")   return setI(c, cd.maxBatchesGlobal, v);
    if (k == "batchSize")          return setI(c, cd.batchSize, v);
    return c.fail("unknown [combat] key: '" + k + "'");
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
    if (name == "mount") {
        if (!c.mounts) return c.fail("[mount] without document context");
        c.mounts->emplace_back();
        c.mount = &c.mounts->back();
        c.doc->cfg.modules.emplace_back();   // 与 mounts 一一对应（resolve 时覆盖）
        c.mod = &c.doc->cfg.modules.back();
        c.sub = ParseCtx::Sub::Mount;
        return true;
    }
    if (name == "mount.slot") {
        if (!c.mount) return c.fail("[mount.slot] before [mount]");
        // 弹架：每节 = 一个实例槽；炮/近防：每节 = 定义里同序号弹种槽的初始备弹
        if (c.mount->role == ModuleRole::Magazine) c.mount->mslots.emplace_back();
        c.sub = ParseCtx::Sub::MountSlot;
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
    if (name == "module.magazine.slot")           { if (!c.mod) return c.fail("["+name+"] before [module]"); c.mod->magazine.slots.emplace_back(); c.sub = ParseCtx::Sub::ModuleMagazineSlot; return true; }
    if (name == "module.ciws")                    { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleCiws; return true; }
    if (name == "module.tank")                    { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleTank; return true; }
    if (name == "module.engine")                  { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleEngine; return true; }
    if (name == "module.rcs")                     { if (!c.mod) return c.fail("["+name+"] before [module]"); c.sub = ParseCtx::Sub::ModuleRcs; return true; }
    if (name == "combat")                         { c.sub = ParseCtx::Sub::Combat; return true; }
    if (name == "control")                        { c.sub = ParseCtx::Sub::Control; return true; }
    return c.fail("unknown section: [" + name + "]");
}

bool applyField(ParseCtx& c, const std::string& k, const std::string& v) {
    switch (c.sub) {
    case ParseCtx::Sub::Top:                     return applyTop(c, k, v);
    case ParseCtx::Sub::Layer:                   return applyLayer(c, k, v);
    case ParseCtx::Sub::LayerSection:            return applySection(c, k, v);
    case ParseCtx::Sub::Mount:                   return applyMount(c, k, v);
    case ParseCtx::Sub::MountSlot:               return applyMountSlot(c, k, v);
    case ParseCtx::Sub::Module:                  return applyModule(c, k, v);
    case ParseCtx::Sub::ModuleGun:               return applyModuleGun(c, k, v);
    case ParseCtx::Sub::ModuleGunSlot:           return applyModuleGunSlot(c, k, v);
    case ParseCtx::Sub::ModuleLauncher:          return applyModuleLauncher(c, k, v);
    case ParseCtx::Sub::ModuleMagazine:          return applyModuleMagazine(c, k, v);
    case ParseCtx::Sub::ModuleMagazineSlot:      return applyModuleMagazineSlot(c, k, v);
    case ParseCtx::Sub::ModuleCiws:              return applyModuleCiws(c, k, v);
    case ParseCtx::Sub::ModuleTank:              return applyModuleTank(c, k, v);
    case ParseCtx::Sub::ModuleEngine:            return applyModuleEngine(c, k, v);
    case ParseCtx::Sub::ModuleRcs:               return applyModuleRcs(c, k, v);
    case ParseCtx::Sub::Combat:                  return applyCombat(c, k, v);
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
    PAY_MSLOT    = 1u << 5,   // [module.magazine.slot]（槽引用）
    PAY_CIWS     = 1u << 8,
    PAY_TANK     = 1u << 9,
    PAY_ENGINE   = 1u << 10,
    PAY_RCS      = 1u << 11,
};

bool checkPayloadRoles(const ShipConfig& cfg,
                       const std::vector<unsigned>& seen, std::string& err) {
    auto label = [](const ShipModule& m) -> std::string {
        const char* nm = m.geom.name;
        return "module '" + std::string(nm && *nm ? nm : "?") + "'";
    };
    for (size_t i = 0; i < cfg.modules.size() && i < seen.size(); ++i) {
        // 该模块见过的载荷节 ↔ role 允许的载荷节
        unsigned s = seen[i];
        if (!s) continue;
        unsigned allowed = 0;
        switch (cfg.modules[i].role) {
        case ModuleRole::Gun:      allowed = PAY_GUN | PAY_SLOT; break;
        case ModuleRole::Launcher: allowed = PAY_LAUNCHER; break;
        case ModuleRole::Magazine: allowed = PAY_MAGAZINE | PAY_MSLOT; break;
        case ModuleRole::Ciws:     allowed = PAY_CIWS; break;
        case ModuleRole::Tank:     allowed = PAY_TANK; break;
        case ModuleRole::Engine:   allowed = PAY_ENGINE; break;
        case ModuleRole::Rcs:      allowed = PAY_RCS; break;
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

    // [mount] 累积（v6 舰船格式）：解析完统一由 ModuleRegistry::resolve 补全固有属性
    std::vector<ModuleMount> mounts;
    ctx.mounts = &mounts;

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
                else if (name == "module.magazine.slot")           bit = PAY_MSLOT;
                else if (name == "module.ciws")                    bit = PAY_CIWS;
                else if (name == "module.tank")                    bit = PAY_TANK;
                else if (name == "module.engine")                  bit = PAY_ENGINE;
                else if (name == "module.rcs")                     bit = PAY_RCS;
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

    // v6 挂载解析：定义拷贝 + 实例覆盖（未挂载的旧式内联模块原样保留）
    if (!mounts.empty()) {
        std::string rErr;
        if (!ModuleRegistry::resolve(out, mounts, &rErr)) {
            if (err) *err = rErr;
            return false;
        }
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
    if (std::strcmp(name, "CC_composite") == 0) return &Materials::CC_COMPOSITE;
    if (std::strcmp(name, "UHMWPE") == 0)   return &Materials::UHMWPE;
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

// ── 值格式化（save 与模块定义写出共用）──
std::string fmtF(float v) { return ValueParse::formatFloat(v); }
std::string fmtI(int v)   { return std::to_string(v); }
std::string fmtB(bool b)  { return b ? std::string("true") : std::string("false"); }
// 字符串：始终带引号写出（支持空格），转义 \\ 与 \"
std::string fmtS(const char* s) {
    std::string r = "\"";
    if (s) for (const char* p = s; *p; ++p) {
        if (*p == '\\' || *p == '"') r += '\\';
        r += *p;
    }
    r += '"';
    return r;
}
std::string fmtC(const sf::Color& c) {
    return std::to_string(c.r) + "," + std::to_string(c.g) + "," + std::to_string(c.b);
}

// ── 单个模块定义块（[module] + role 匹配的载荷节）──
// 舰船 save（v6 已不用，见 [mount]）与 ModuleDefIO::save（data/modules/*.txt）共用。
// ★ 不写实例参数：cx/cy/rotation/射界/初始备弹/长宽 归挂载实例。
void writeModuleBlockImpl(std::ostream& f, const ShipModule& m) {
    const ModuleSpec& g = m.geom;
    f << "[module]\n";
    f << "id = "          << fmtS(g.id) << "\n";
    f << "name = "        << fmtS(g.name) << "\n";
    f << "role = "        << enumStr(kRole, static_cast<int>(m.role)) << "\n";
    f << "shape = "       << enumStr(kShape, static_cast<int>(g.shape)) << "\n";
    f << "hw = "          << fmtF(g.hw) << "\n";
    f << "hh = "          << fmtF(g.hh) << "\n";
    f << "bottomHW = "    << fmtF(g.bottomHW) << "\n";
    f << "material = "    << materialNameStr(g.material) << "\n";
    f << "thickness = "   << fmtF(g.thickness) << "\n";
    f << "color = "       << fmtC(g.color) << "\n";
    f << "type = "        << enumStr(kModuleType, static_cast<int>(g.type)) << "\n";
    f << "canCookoff = "  << fmtB(m.canCookoff) << "\n";

    switch (m.role) {
    case ModuleRole::Gun: {
        f << "[module.gun]\n";
        f << "cooldown = "   << fmtF(m.gun.cooldown_s) << "\n";
        f << "rotSpeed = "       << fmtF(m.gun.rotSpeed_dps) << "\n";
        f << "barrelLength = "   << fmtF(m.gun.barrelLength_m) << "\n";
        f << "barrelRadius = "   << fmtF(m.gun.barrelRadius_m) << "\n";
        for (const auto& slot : m.gun.slots) {
            const AmmoType& a = slot.ammo;
            f << "[module.gun.slot]\n";
            f << "name = "        << fmtS(a.name) << "\n";
            f << "material = "    << materialNameStr(a.projMaterial) << "\n";
            f << "radius = "      << fmtF(a.projRadius_m) << "\n";
            f << "length = "      << fmtF(a.projLength_m) << "\n";
            f << "speed = "       << fmtF(a.bulletSpeed) << "\n";
            f << "spreadParallel = " << fmtF(a.spreadParallel) << "\n";
            f << "spreadPerp = "     << fmtF(a.spreadPerp) << "\n";
            f << "color = "       << fmtC(a.color) << "\n";
            f << "ammoPerShot = " << fmtI(a.ammoPerShot) << "\n";
            f << "tracerWidth = " << fmtF(a.tracerWidth) << "\n";
            // 弹头：按名字引用硬编码表；不写 = 无弹头（纯穿甲弹）
            if (a.warheadId) f << "warhead = " << fmtS(a.warheadId) << "\n";
            f << "capacity = "    << fmtI(slot.capacity) << "\n";
        }
        break;
    }
    case ModuleRole::Launcher: {
        f << "[module.launcher]\n";
        f << "cooldown = " << fmtF(m.launcher.cooldown_s) << "\n";
        break;
    }
    case ModuleRole::Magazine: {
        f << "[module.magazine]\n";
        f << "canBeamRiding = " << fmtB(m.magazine.canBeamRiding) << "\n";
        // 候选弹种清单（挂载实例的弹种来源）；槽本身是实例数据，定义里不写
        f << "candidates = ";
        for (size_t i = 0; i < m.magazine.candidates.size(); ++i) {
            if (i) f << ", ";
            f << fmtS(m.magazine.candidates[i]);
        }
        f << "\n";
        break;
    }
    case ModuleRole::Ciws: {
        const AmmoType& a = m.ciws.ammo;
        f << "[module.ciws]\n";
        f << "cooldown = "    << fmtF(m.ciws.cooldown_s) << "\n";
        f << "closingTime = " << fmtF(m.ciws.closingTime_s) << "\n";
        f << "rotSpeed = "        << fmtF(m.ciws.rotSpeed_dps) << "\n";
        f << "barrelLength = "    << fmtF(m.ciws.barrelLength_m) << "\n";
        f << "barrelRadius = "    << fmtF(m.ciws.barrelRadius_m) << "\n";
        f << "capacity = "    << fmtI(m.ciws.capacity) << "\n";
        f << "name = "        << fmtS(a.name) << "\n";
        f << "material = "    << materialNameStr(a.projMaterial) << "\n";
        f << "radius = "      << fmtF(a.projRadius_m) << "\n";
        f << "length = "      << fmtF(a.projLength_m) << "\n";
        f << "speed = "       << fmtF(a.bulletSpeed) << "\n";
        f << "spreadParallel = " << fmtF(a.spreadParallel) << "\n";
        f << "spreadPerp = "     << fmtF(a.spreadPerp) << "\n";
        f << "color = "       << fmtC(a.color) << "\n";
        f << "ammoPerShot = " << fmtI(a.ammoPerShot) << "\n";
        f << "tracerWidth = " << fmtF(a.tracerWidth) << "\n";
        break;
    }
    case ModuleRole::Tank: {
        f << "[module.tank]\n";
        f << "fluid = "           << enumStr(kFluid, static_cast<int>(m.tank.fluid)) << "\n";
        f << "priority = "        << fmtI(m.tank.priority) << "\n";
        f << "reserveFraction = " << fmtF(m.tank.reserveFraction) << "\n";
        break;
    }
    case ModuleRole::Engine: {
        f << "[module.engine]\n";
        f << "type = "            << enumStr(kEngineType, static_cast<int>(m.engine.type)) << "\n";
        f << "expansionRatio = "  << fmtF(m.engine.expansionRatio) << "\n";
        f << "maxThrust = "       << fmtF(m.engine.maxThrust_N) << "\n";
        f << "exhaustVelocity = " << fmtF(m.engine.exhaustVelocity_mps) << "\n";
        f << "gimbalRate = "      << fmtF(m.engine.gimbalRate_dps) << "\n";
        f << "gimbalLimit = "     << fmtF(m.engine.gimbalLimit_deg) << "\n";
        break;
    }
    case ModuleRole::Rcs: {
        f << "[module.rcs]\n";
        f << "thrustPerNozzle = " << fmtF(m.rcs.thrustPerNozzle_N) << "\n";
        f << "exhaustVelocity = " << fmtF(m.rcs.exhaustVelocity_mps) << "\n";
        f << "fluid = "           << enumStr(kFluid, static_cast<int>(m.rcs.fluid)) << "\n";
        f << "nozzleCount = "     << fmtI(m.rcs.nozzleCount) << "\n";
        break;
    }
    default:
        break;  // Hull / Nozzle 无载荷
    }
}

}  // namespace

bool save(const ShipConfig& cfg, const std::string& path, std::string* err) {
    std::ofstream f(path);
    if (!f) { if (err) *err = "cannot open for write: " + path; return false; }

    // 值格式化（float 用 %.9g 无损往返）
    auto F = fmtF;
    auto I = fmtI;
    auto B = fmtB;
    auto S = fmtS;

    f << "# Space STG ship config (written by ShipConfigIO::save)\n";
    f << "version = " << kFormatVersion << "\n";

    // ── 顶层标量 ──
    f << "prefabId = "      << S(cfg.prefabId) << "\n";
    f << "name = "          << S(cfg.name) << "\n";
    f << "baseClass = "     << enumStr(kBaseClass, static_cast<int>(cfg.baseClass)) << "\n";
    f << "structureMass = " << F(cfg.structureMass_kg) << "\n";
    f << "maxAngularVel = " << F(cfg.maxAngularVel_dps) << "\n";
    f << "angularAccel = "  << F(cfg.angularAccel_dps2) << "\n";
    f << "reactionWheelTorque = " << F(cfg.reactionWheelTorque_Nm) << "\n";
    f << "hasCrew = "       << B(cfg.hasCrew) << "\n";
    f << "crewHP = "        << F(cfg.crewHP) << "\n";
    f << "canTrackTarget = "<< B(cfg.canTrackTarget) << "\n";
    f << "radarRange = "    << F(cfg.radarRange_m) << "\n";
    f << "hasECM = "        << B(cfg.hasECM) << "\n";
    f << "hasDecoy = "      << B(cfg.hasDecoy) << "\n";
    f << "canRepair = "     << B(cfg.canRepair) << "\n";
    f << "forceNoRadar = "  << B(cfg.forceNoRadar) << "\n";
    f << "forceNoECM = "    << B(cfg.forceNoECM) << "\n";
    f << "reflective = "     << (cfg.isReflective ? "REF_on" : "REF_off") << "\n";

    // ── 船壳层 + 段 ──
    for (const auto& layer : cfg.layers) {
        f << "[layer]\n";
        f << "material = "   << materialNameStr(layer.material) << "\n";
        f << "thickness = "  << F(layer.thickness_m) << "\n";
        for (const auto& s : layer.hullSections) {
            f << "[layer.section]\n";
            f << "yStart = "   << F(s.yStart) << "\n";
            f << "yEnd = "     << F(s.yEnd) << "\n";
            f << "wStart = "   << F(s.wStart) << "\n";
            f << "wEnd = "     << F(s.wEnd) << "\n";
            // segments 不落盘：程序按装配时注入的段长推导
        }
    }

    // ── 模块挂载（v6：只写模块 id + 实例参数；固有属性在 data/modules/*.txt）──
    for (const auto& m : cfg.modules) {
        const ModuleSpec& g = m.geom;
        // 引用键 = id（v7）；旧内联模块可能尚未回填 → 回落 name
        const char* mid = (g.id && *g.id) ? g.id : g.name;
        const ShipModule* def = ModuleRegistry::get(mid);   // 判定"满弹"哨兵用

        f << "[mount]\n";
        f << "module = "     << S(mid) << "\n";
        f << "cx = "         << F(g.cx) << "\n";
        f << "cy = "         << F(g.cy) << "\n";
        f << "rotation = "   << F(g.rotation_deg) << "\n";

        switch (m.role) {
        case ModuleRole::Gun: {
            f << "arcStart = " << F(m.gun.firingArcStart_deg) << "\n";
            f << "arcEnd = "   << F(m.gun.firingArcEnd_deg) << "\n";
            for (size_t k = 0; k < m.gun.slots.size(); ++k) {
                // 初始备弹：与定义容量相同 → 写 -1（满弹，跟随定义变化）
                int n = m.gun.slots[k].capacity;
                if (def && k < def->gun.slots.size() && n == def->gun.slots[k].capacity) n = -1;
                f << "[mount.slot]\n";
                f << "ammo = " << I(n) << "\n";
            }
            break;
        }
        case ModuleRole::Ciws: {
            f << "arcStart = " << F(m.ciws.firingArcStart_deg) << "\n";
            f << "arcEnd = "   << F(m.ciws.firingArcEnd_deg) << "\n";
            int n = m.ciws.capacity;
            if (def && n == def->ciws.capacity) n = -1;
            f << "[mount.slot]\n";
            f << "ammo = " << I(n) << "\n";
            break;
        }
        case ModuleRole::Magazine: {
            for (const auto& s : m.magazine.slots) {
                f << "[mount.slot]\n";
                f << "missile = " << S(s.missileId) << "\n";
                f << "count = "  << I(s.count) << "\n";
            }
            break;
        }
        case ModuleRole::Tank: {
            // 储罐长宽是实例参数（容量随几何推导）
            f << "hw = " << F(g.hw) << "\n";
            f << "hh = " << F(g.hh) << "\n";
            // 并排罐组：1 个 [mount] = 一整排（1 = 单罐，不写该键）
            if (m.tank.rack > 1) f << "rack = " << I(m.tank.rack) << "\n";
            break;
        }
        default:
            break;   // Hull / Launcher / Engine / Nozzle：只有位置 + 朝向
        }
    }

    // ── 火控 / 操控 ──
    f << "[combat]\n";
    f << "phi = "               << F(cfg.combat.phi) << "\n";
    f << "ciwsMaxTime = "       << F(cfg.combat.ciwsMaxTime) << "\n";
    f << "interceptorMinRange_m = " << F(cfg.combat.interceptorMinRange_m) << "\n";
    f << "gunAlignTolerance_deg = " << F(cfg.combat.gunAlignTolerance_deg) << "\n";
    f << "asmSalvoCount = "     << I(cfg.combat.asmSalvoCount) << "\n";
    f << "maxBatchesPerShip = " << I(cfg.combat.maxBatchesPerShip) << "\n";
    f << "maxBatchesGlobal = "  << I(cfg.combat.maxBatchesGlobal) << "\n";
    f << "batchSize = "         << I(cfg.combat.batchSize) << "\n";

    f << "[control]\n";
    f << "throttleMin = "    << F(cfg.control.throttleMin) << "\n";
    f << "throttleMax = "    << F(cfg.control.throttleMax) << "\n";
    f << "afterburnerMax = " << F(cfg.control.afterburnerMax) << "\n";

    return true;
}

int formatVersion() { return kFormatVersion; }

void writeModuleBlock(std::ostream& f, const ShipModule& m) {
    writeModuleBlockImpl(f, m);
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
