#include "ModFields.h"
#include "../shipyard/MissileRegistry.h"
#include "../shipyard/ModuleRegistry.h"
#include "../shipyard/ValueParse.h"
#include "../contract/Material.h"   // materialNameStr
#include "../system/fluid/Tank.h"       // TankCapacityKg
#include <algorithm>
#include <cstring>

// ============================================================
// 字段映射层实现（模型层）：cfg ↔ ModField 双向转换
// ============================================================

namespace {

// ── 枚举序表（序 == 显示名数组序；值对应各 enum class 默认序）──
constexpr ModuleRole kRoles[] = {
    ModuleRole::Hull, ModuleRole::Gun, ModuleRole::Launcher, ModuleRole::Magazine,
    ModuleRole::Ciws, ModuleRole::Tank, ModuleRole::Engine, ModuleRole::Nozzle,
    ModuleRole::Rcs,
};
constexpr const char* kRoleNames[] = {
    "Hull", "Gun", "Launcher", "Magazine", "Ciws", "Tank", "Engine", "Nozzle",
    "Rcs",
};
constexpr ModuleShape kShapes[] = { ModuleShape::Rect, ModuleShape::Trap, ModuleShape::Oct };
constexpr const char* kShapeNames[] = { "Rect", "Trap", "Oct" };
constexpr ModuleType kTypes[] = {
    ModuleType::Structure, ModuleType::Attack, ModuleType::PowerGen, ModuleType::PowerStorage,
    ModuleType::Crew, ModuleType::Propulsion, ModuleType::Ammo,
};
constexpr const char* kTypeNames[] = {
    "Structure", "Attack", "PowerGen", "PowerStorage", "Crew", "Propulsion", "Ammo",
};
constexpr EngineDef::Type kEngineTypes[] = {
    EngineDef::Type::None, EngineDef::Type::Fusion, EngineDef::Type::Chemical,
};
constexpr const char* kEngineTypeNames[] = { "None", "Fusion", "Chemical" };
constexpr FluidType kFluids[] = { FluidType::Deut, FluidType::H2O };
constexpr const char* kFluidNames[] = { "Deut", "H2O" };
// RCS 喷口数量下拉：索引 0/1/2 ↔ 个数 1/2/3（摆法见 RcsNozzleAngles_deg）
constexpr const char* kRcsNozzleCountNames[] = { "1", "2", "3" };
constexpr const Material* kMaterials[] = {
    &Materials::STEEL, &Materials::TUNGSTEN, &Materials::ALUMINUM, &Materials::TITANIUM,
    &Materials::CC_COMPOSITE, &Materials::UHMWPE,
};
constexpr size_t kMatCount = sizeof(kMaterials) / sizeof(kMaterials[0]);

}  // namespace

int materialCount() { return static_cast<int>(kMatCount); }
const Material* materialAt(int idx) {
    return (idx >= 0 && idx < static_cast<int>(kMatCount)) ? kMaterials[idx] : nullptr;
}

namespace {

// 枚举 → 显示名（不在表内回退到首项）
template <typename E, size_t N>
const char* eName(const E& val, const E(&order)[N], const char* const(&names)[N]) {
    for (size_t i = 0; i < N; ++i)
        if (order[i] == val) return names[i];
    return names[0];
}
template <typename E, size_t N>
int idxOf(const E& val, const E(&order)[N]) {
    for (size_t i = 0; i < N; ++i)
        if (order[i] == val) return static_cast<int>(i);
    return 0;
}
int idxOfMat(const Material* m) {
    for (size_t i = 0; i < kMatCount; ++i)
        if (kMaterials[i] == m) return static_cast<int>(i);
    return 0;
}

// 槽访问
const AmmoSlot* gunSlot(const ShipModule& M, int extra) {
    return (extra >= 0 && extra < static_cast<int>(M.gun.slots.size()))
               ? &M.gun.slots[extra] : nullptr;
}
AmmoSlot* gunSlot(ShipModule& M, int extra) {
    return (extra >= 0 && extra < static_cast<int>(M.gun.slots.size()))
               ? &M.gun.slots[extra] : nullptr;
}

// ── 弹种候选清单（挂载编辑器限定为定义里的 candidates）──
// cand 为空 → 回退全局注册表（定义编辑器里选候选弹种时用）。
const std::vector<const char*>* candList(const std::vector<const char*>* c) {
    return (c && !c->empty()) ? c : nullptr;
}
const char* missileIdAt(int idx, const std::vector<const char*>* cand) {
    if (const std::vector<const char*>* c = candList(cand))
        return (idx >= 0 && idx < static_cast<int>(c->size())) ? (*c)[static_cast<size_t>(idx)]
                                                               : nullptr;
    const auto& ids = MissileRegistry::ids();
    return (idx >= 0 && idx < static_cast<int>(ids.size()))
               ? ids[static_cast<size_t>(idx)].c_str() : nullptr;
}
int missileIndexOf(const char* id, const std::vector<const char*>* cand) {
    if (id) {
        if (const std::vector<const char*>* c = candList(cand)) {
            for (size_t i = 0; i < c->size(); ++i)
                if ((*c)[i] && std::strcmp((*c)[i], id) == 0) return static_cast<int>(i);
            return 0;
        }
        const auto& ids = MissileRegistry::ids();
        for (size_t i = 0; i < ids.size(); ++i)
            if (ids[i] == id) return static_cast<int>(i);
    }
    return 0;
}

// 格式化
std::string colorStr(const sf::Color& c) {
    return std::to_string(static_cast<int>(c.r)) + "," +
           std::to_string(static_cast<int>(c.g)) + "," +
           std::to_string(static_cast<int>(c.b));
}

// ── 文本字段解析（ValueParse 薄封装；非负钳位 + 错误信息）──
// 说明：applyModField 内共用同一套，避免每个 case 重复 parse + 报错样板。
struct FieldParser {
    const std::string& text;
    std::string& err;
    bool f(float& dst, const char* nm, bool nonNeg) {
        float v;
        if (!ValueParse::parseFloat(text, v)) { err = std::string("invalid ") + nm; return false; }
        dst = nonNeg ? std::max(0.f, v) : v;
        return true;
    }
    bool i(int& dst, const char* nm, int minV) {
        int v;
        if (!ValueParse::parseInt(text, v)) { err = std::string("invalid ") + nm; return false; }
        dst = std::max(minV, v);
        return true;
    }
    bool c(sf::Color& dst) {
        sf::Color col;
        if (!ValueParse::parseColor(text, col)) { err = "invalid color (r,g,b)"; return false; }
        dst = col;
        return true;
    }
    bool s(ShipConfigIO::ShipDocument& doc, const char*& dst) {
        std::string str;
        if (!ValueParse::parseString(text, str)) { err = "invalid string"; return false; }
        dst = dupString(doc, str);
        return true;
    }
};

}  // namespace

// ════════════════════════════════════════════════════════════
// 文档访问 / 字符串池
// ════════════════════════════════════════════════════════════
ShipModule* modAt(ShipConfigIO::ShipDocument& doc, int mi) {
    return (mi >= 0 && mi < static_cast<int>(doc.cfg.modules.size()))
               ? &doc.cfg.modules[mi] : nullptr;
}
const ShipModule* modAt(const ShipConfigIO::ShipDocument& doc, int mi) {
    return (mi >= 0 && mi < static_cast<int>(doc.cfg.modules.size()))
               ? &doc.cfg.modules[mi] : nullptr;
}
const char* dupString(ShipConfigIO::ShipDocument& doc, const std::string& s) {
    doc.strings.push_back(s);
    return doc.strings.back().c_str();
}

// ════════════════════════════════════════════════════════════
// 下拉菜单选项表
// ════════════════════════════════════════════════════════════
int enumOptionCount(ModField f, const std::vector<const char*>* magCand) {
    switch (f) {
    case ModField::Role:           return static_cast<int>(sizeof(kRoles) / sizeof(kRoles[0]));
    case ModField::Shape:          return static_cast<int>(sizeof(kShapes) / sizeof(kShapes[0]));
    case ModField::Type:           return static_cast<int>(sizeof(kTypes) / sizeof(kTypes[0]));
    case ModField::Material:       return static_cast<int>(kMatCount);
    case ModField::EngineType:     return static_cast<int>(sizeof(kEngineTypes) / sizeof(kEngineTypes[0]));
    case ModField::TankFluid:      return static_cast<int>(sizeof(kFluids) / sizeof(kFluids[0]));
    case ModField::RcsFluid:       return static_cast<int>(sizeof(kFluids) / sizeof(kFluids[0]));
    case ModField::RcsNozzleCount: return 3;
    case ModField::MagSlotMissile:
    case ModField::MagCandidateAdd: {
        if (const std::vector<const char*>* c = candList(magCand))
            return static_cast<int>(c->size());
        return static_cast<int>(MissileRegistry::ids().size());
    }
    // 弹头：下拉索引 0 = "(none)"（无弹头 = 纯穿甲弹），其余 = 可挂炮弹的弹头表项
    case ModField::GunSlotWarhead: return 1 + Warheads::shellPickableCount();
    case ModField::MountDef:       return static_cast<int>(ModuleRegistry::ids().size());
    case ModField::GunSlotMaterial:
    case ModField::CiwsMat:        return static_cast<int>(kMatCount);
    default: return 0;
    }
}
const char* enumOptionName(ModField f, int idx, const std::vector<const char*>* magCand) {
    switch (f) {
    case ModField::Role:       return kRoleNames[idx];
    case ModField::Shape:      return kShapeNames[idx];
    case ModField::Type:       return kTypeNames[idx];
    case ModField::Material:   return materialAt(idx)->name;
    case ModField::EngineType: return kEngineTypeNames[idx];
    case ModField::TankFluid:  return kFluidNames[idx];
    case ModField::RcsFluid:       return kFluidNames[idx];
    case ModField::RcsNozzleCount: return kRcsNozzleCountNames[idx];
    case ModField::MagSlotMissile: return missileIdAt(idx, magCand);
    case ModField::MagCandidateAdd: return missileIdAt(idx, nullptr);   // 候选来源=全局注册表
    case ModField::GunSlotWarhead: {
        if (idx <= 0) return "(none)";                    // 0 = 无弹头
        const WarheadDef* w = Warheads::shellPickableAt(idx - 1);
        return w ? w->name : "";
    }
    // 下拉显示显示名（可重复）；选中/赋值一律走 id
    case ModField::MountDef:   return ModuleRegistry::displayName(static_cast<size_t>(idx));
    case ModField::GunSlotMaterial:
    case ModField::CiwsMat:    return materialAt(idx)->name;
    default: return "";
    }
}
int enumCurrentIndex(const ShipModule& M, ModField f, int extra,
                     const std::vector<const char*>* magCand) {
    switch (f) {
    case ModField::Role:       return idxOf(M.role, kRoles);
    case ModField::Shape:      return idxOf(M.geom.shape, kShapes);
    case ModField::Type:       return idxOf(M.geom.type, kTypes);
    case ModField::Material:   return idxOfMat(M.geom.material);
    case ModField::EngineType: return idxOf(M.engine.type, kEngineTypes);
    case ModField::TankFluid:  return idxOf(M.tank.fluid, kFluids);
    case ModField::RcsFluid:       return idxOf(M.rcs.fluid, kFluids);
    case ModField::RcsNozzleCount: return std::clamp(M.rcs.nozzleCount, 1, 3) - 1;
    case ModField::MagSlotMissile: {
        if (extra < 0 || extra >= static_cast<int>(M.magazine.slots.size())) return 0;
        return missileIndexOf(M.magazine.slots[extra].missileId, magCand);
    }
    case ModField::MountDef: {
        const auto& ids = ModuleRegistry::ids();
        for (size_t i = 0; i < ids.size(); ++i)
            if (M.geom.id && ids[i] == M.geom.id) return static_cast<int>(i);
        return 0;
    }
    case ModField::GunSlotMaterial: {
        const AmmoSlot* s = gunSlot(M, extra);
        return s ? idxOfMat(s->ammo.projMaterial) : 0;
    }
    case ModField::GunSlotWarhead: {
        const AmmoSlot* s = gunSlot(M, extra);
        if (!s) return 0;
        const int i = Warheads::shellPickableIndex(s->ammo.warhead());
        return i < 0 ? 0 : i + 1;   // 不在可选清单 → 显示为 (none)
    }
    case ModField::CiwsMat:    return idxOfMat(M.ciws.ammo.projMaterial);
    default: return 0;
    }
}
bool enumApplyIndex(ShipModule& M, ModField f, int extra, int idx,
                    const std::vector<const char*>* magCand) {
    switch (f) {
    case ModField::Role:       M.role = kRoles[idx]; return true;
    case ModField::Shape:      M.geom.shape = kShapes[idx]; return false;
    case ModField::Type:       M.geom.type = kTypes[idx]; return false;
    case ModField::Material:   M.geom.material = kMaterials[idx]; return false;
    case ModField::EngineType: M.engine.type = kEngineTypes[idx]; return true;
    case ModField::TankFluid:  M.tank.fluid = kFluids[idx]; return true;
    case ModField::RcsFluid:       M.rcs.fluid = kFluids[idx]; return false;
    case ModField::RcsNozzleCount: M.rcs.nozzleCount = std::clamp(idx + 1, 1, 3); return false;
    case ModField::MountDef: {   // 只改挂载键；整块重新解析由 ModuleEditor 负责
        const auto& ids = ModuleRegistry::ids();
        if (idx < 0 || idx >= static_cast<int>(ids.size())) return false;
        // ★ 指向 m_order 元素，reload() 后失效 —— 仅作过渡值，
        //   调用方（ModuleEditor::applyMountDef）随即用 resolveOne 整块覆盖 *M。
        M.geom.id = ids[static_cast<size_t>(idx)].c_str();
        return true;
    }
    case ModField::MagCandidateAdd: {   // 追加候选弹种（已存在则跳过）
        const auto& ids = MissileRegistry::ids();
        if (idx < 0 || idx >= static_cast<int>(ids.size())) return false;
        for (const char* c : M.magazine.candidates)
            if (c && ids[static_cast<size_t>(idx)] == c) return true;   // 已在清单 → 仅重建
        M.magazine.candidates.push_back(ids[static_cast<size_t>(idx)].c_str());
        return true;    // 候选行数变化 → 重建
    }
    case ModField::MagSlotMissile: {
        if (extra < 0 || extra >= static_cast<int>(M.magazine.slots.size())) return false;
        const char* id = missileIdAt(idx, magCand);
        const MissileAmmoType* def = id ? MissileRegistry::get(id) : nullptr;
        if (!def) return false;
        auto& s = M.magazine.slots[extra];
        s.missileId = def->id;    // 指向注册表驻留 id（进程级稳定）
        s.ammo      = *def;       // 弹种拷贝
        return false;
    }
    case ModField::GunSlotMaterial: {
        if (AmmoSlot* s = gunSlot(M, extra)) s->ammo.projMaterial = kMaterials[idx];
        return false;
    }
    case ModField::GunSlotWarhead: {
        AmmoSlot* s = gunSlot(M, extra);
        if (!s) return false;
        const WarheadDef* w = (idx <= 0) ? nullptr : Warheads::shellPickableAt(idx - 1);
        // 指向表内字面量（进程级稳定），与解析期指向文档串池同寿命口径
        s->ammo.warheadId = w ? w->name : nullptr;
        return false;
    }
    case ModField::CiwsMat:    M.ciws.ammo.projMaterial = kMaterials[idx]; return false;
    default: return false;
    }
}

// ════════════════════════════════════════════════════════════
// 推导量同步（与 ShipHardware::Build 装配一致）
// ════════════════════════════════════════════════════════════
void syncDerivedModule(ShipModule& M) {
    if (M.role == ModuleRole::Tank) {
        M.tank.voidFactor  = RackVoidFactor(M.tank.rack);   // 虚空容积系数（并排罐组补偿）
        M.tank.capacity_kg = TankCapacityKg(M.geom.hw, M.geom.hh, M.tank.fluid)
                           * M.tank.voidFactor;
    }
    else if (M.role == ModuleRole::Engine) {
        M.engine.reactorVolume_m3 = ReactorVolumeM3(M.geom.hw);
        M.geom.hh = M.geom.hw;
    }
}

// ════════════════════════════════════════════════════════════
// cfg 当前值 → 规范字符串
// ════════════════════════════════════════════════════════════
std::string modFieldString(const ShipConfigIO::ShipDocument& doc, int mi,
                           ModField f, int extra) {
    const ShipModule* M = modAt(doc, mi);
    if (!M) return "";
    switch (f) {
    // ── 通用 ──
    case ModField::Name:      return M->geom.name ? M->geom.name : "";
    case ModField::MountDef:  return M->geom.name ? M->geom.name : "";
    case ModField::Role:      return eName(M->role, kRoles, kRoleNames);
    case ModField::Shape:     return eName(M->geom.shape, kShapes, kShapeNames);
    case ModField::Cx:        return ValueParse::formatFloat(M->geom.cx);
    case ModField::Cy:        return ValueParse::formatFloat(M->geom.cy);
    case ModField::Rotation:  return ValueParse::formatFloat(M->geom.rotation_deg);
    case ModField::Hw:        return ValueParse::formatFloat(M->geom.hw);
    case ModField::Hh:        return ValueParse::formatFloat(M->geom.hh);
    case ModField::BottomHW:  return ValueParse::formatFloat(M->geom.bottomHW);
    case ModField::Material:  return materialNameStr(M->geom.material);
    case ModField::Thickness: return ValueParse::formatFloat(M->geom.thickness);
    case ModField::Color:     return colorStr(M->geom.color);
    case ModField::Type:      return eName(M->geom.type, kTypes, kTypeNames);
    case ModField::CanCookoff: return M->canCookoff ? "true" : "false";
    // ── Gun ──
    case ModField::GunCooldown:   return ValueParse::formatFloat(M->gun.cooldown_s);
    case ModField::GunRotSpeed:       return ValueParse::formatFloat(M->gun.rotSpeed_dps);
    case ModField::GunBarrelLength:   return ValueParse::formatFloat(M->gun.barrelLength_m);
    case ModField::GunBarrelRadius:   return ValueParse::formatFloat(M->gun.barrelRadius_m);
    case ModField::GunFiringArcStart: return ValueParse::formatFloat(M->gun.firingArcStart_deg);
    case ModField::GunFiringArcEnd:   return ValueParse::formatFloat(M->gun.firingArcEnd_deg);
    case ModField::GunSlotName:
    case ModField::GunSlotMaterial:
    case ModField::GunSlotRadius:
    case ModField::GunSlotLength:
    case ModField::GunSlotSpeed:
    case ModField::GunSlotSpreadPar:
    case ModField::GunSlotSpreadPerp:
    case ModField::GunSlotColor:
    case ModField::GunSlotAmmoPerShot:
    case ModField::GunSlotTracerWidth:
    case ModField::GunSlotWarhead:
    case ModField::GunSlotCapacity: {
        const AmmoSlot* s = gunSlot(*M, extra);
        if (!s) return "";
        switch (f) {
        case ModField::GunSlotName:   return s->ammo.name ? s->ammo.name : "";
        case ModField::GunSlotMaterial: return materialNameStr(s->ammo.projMaterial);
        case ModField::GunSlotRadius: return ValueParse::formatFloat(s->ammo.projRadius_m);
        case ModField::GunSlotLength: return ValueParse::formatFloat(s->ammo.projLength_m);
        case ModField::GunSlotSpeed:  return ValueParse::formatFloat(s->ammo.bulletSpeed);
        case ModField::GunSlotSpreadPar:  return ValueParse::formatFloat(s->ammo.spreadParallel);
        case ModField::GunSlotSpreadPerp: return ValueParse::formatFloat(s->ammo.spreadPerp);
        case ModField::GunSlotColor:  return colorStr(s->ammo.color);
        case ModField::GunSlotAmmoPerShot: return std::to_string(s->ammo.ammoPerShot);
        case ModField::GunSlotTracerWidth: return ValueParse::formatFloat(s->ammo.tracerWidth);
        case ModField::GunSlotWarhead: return s->ammo.warheadId ? s->ammo.warheadId : "";
        case ModField::GunSlotCapacity: return std::to_string(s->capacity);
        default: return "";
        }
    }
    // ── Launcher ──
    case ModField::LauncherCooldown: return ValueParse::formatFloat(M->launcher.cooldown_s);
    // ── Magazine ──
    case ModField::MagCandidateAdd: return "(+ add candidate)";
    case ModField::MagCanBeamRiding: return M->magazine.canBeamRiding ? "true" : "false";
    case ModField::MagSlotMissile:
    case ModField::MagSlotCount: {
        if (extra < 0 || extra >= static_cast<int>(M->magazine.slots.size())) return "";
        const auto& s = M->magazine.slots[static_cast<size_t>(extra)];
        switch (f) {
        case ModField::MagSlotMissile: return s.missileId ? s.missileId : "";
        case ModField::MagSlotCount:   return std::to_string(s.count);
        default: return "";
        }
    }
    // ── Ciws ──
    case ModField::CiwsCooldown:   return ValueParse::formatFloat(M->ciws.cooldown_s);
    case ModField::CiwsClosingTime: return ValueParse::formatFloat(M->ciws.closingTime_s);
    case ModField::CiwsCapacity:   return std::to_string(M->ciws.capacity);
    case ModField::CiwsMat:        return materialNameStr(M->ciws.ammo.projMaterial);
    case ModField::CiwsRadius:     return ValueParse::formatFloat(M->ciws.ammo.projRadius_m);
    case ModField::CiwsLength:     return ValueParse::formatFloat(M->ciws.ammo.projLength_m);
    case ModField::CiwsSpeed:      return ValueParse::formatFloat(M->ciws.ammo.bulletSpeed);
    case ModField::CiwsSpreadPar:  return ValueParse::formatFloat(M->ciws.ammo.spreadParallel);
    case ModField::CiwsSpreadPerp: return ValueParse::formatFloat(M->ciws.ammo.spreadPerp);
    case ModField::CiwsColor:      return colorStr(M->ciws.ammo.color);
    case ModField::CiwsPerShot:    return std::to_string(M->ciws.ammo.ammoPerShot);
    case ModField::CiwsTracerWidth: return ValueParse::formatFloat(M->ciws.ammo.tracerWidth);
    case ModField::CiwsRotSpeed:       return ValueParse::formatFloat(M->ciws.rotSpeed_dps);
    case ModField::CiwsBarrelLength:   return ValueParse::formatFloat(M->ciws.barrelLength_m);
    case ModField::CiwsBarrelRadius:   return ValueParse::formatFloat(M->ciws.barrelRadius_m);
    case ModField::CiwsFiringArcStart: return ValueParse::formatFloat(M->ciws.firingArcStart_deg);
    case ModField::CiwsFiringArcEnd:   return ValueParse::formatFloat(M->ciws.firingArcEnd_deg);
    // ── Tank ──
    case ModField::TankFluid:          return eName(M->tank.fluid, kFluids, kFluidNames);
    case ModField::TankPriority:       return std::to_string(M->tank.priority);
    case ModField::TankReserveFraction: return ValueParse::formatFloat(M->tank.reserveFraction);
    case ModField::TankRack:           return std::to_string(M->tank.rack);
    // ── Engine ──
    case ModField::EngineType:         return eName(M->engine.type, kEngineTypes, kEngineTypeNames);
    case ModField::EngineExpansionRatio: return ValueParse::formatFloat(M->engine.expansionRatio);
    case ModField::EngineMaxThrust:    return ValueParse::formatFloat(M->engine.maxThrust_N);
    case ModField::EngineVe:           return ValueParse::formatFloat(M->engine.exhaustVelocity_mps);
    case ModField::EngineGimbalRate:   return ValueParse::formatFloat(M->engine.gimbalRate_dps);
    case ModField::EngineGimbalLimit:  return ValueParse::formatFloat(M->engine.gimbalLimit_deg);
    // ── Rcs ──
    case ModField::RcsThrust:      return ValueParse::formatFloat(M->rcs.thrustPerNozzle_N);
    case ModField::RcsVe:          return ValueParse::formatFloat(M->rcs.exhaustVelocity_mps);
    case ModField::RcsFluid:       return eName(M->rcs.fluid, kFluids, kFluidNames);
    case ModField::RcsNozzleCount: return std::to_string(std::clamp(M->rcs.nozzleCount, 1, 3));
    }
    return "";
}

// ════════════════════════════════════════════════════════════
// 提交文本 → 写回 cfg
// ════════════════════════════════════════════════════════════
bool applyModField(ShipConfigIO::ShipDocument& doc, int mi, ModField f, int extra,
                   const std::string& text, std::string& err) {
    ShipModule* M = modAt(doc, mi);
    if (!M) { err = "no module"; return false; }
    FieldParser P{ text, err };

    switch (f) {
    // ── 通用（枚举/材料/布尔走按钮，不到这里）──
    case ModField::Name:      return P.s(doc, M->geom.name);
    case ModField::Cx:        return P.f(M->geom.cx, "cx", false);
    case ModField::Cy:        return P.f(M->geom.cy, "cy", false);
    case ModField::Rotation:  return P.f(M->geom.rotation_deg, "rotation", false);
    case ModField::Hw:        return P.f(M->geom.hw, "hw", true);
    case ModField::Hh:        return P.f(M->geom.hh, "hh", true);
    case ModField::BottomHW:  return P.f(M->geom.bottomHW, "bottomHW", true);
    case ModField::Thickness: return P.f(M->geom.thickness, "thickness", true);
    case ModField::Color:     return P.c(M->geom.color);
    // ── Gun ──
    case ModField::GunCooldown:   return P.f(M->gun.cooldown_s, "cooldown", true);
    case ModField::GunRotSpeed:       return P.f(M->gun.rotSpeed_dps, "rotSpeed", true);
    case ModField::GunBarrelLength:   return P.f(M->gun.barrelLength_m, "barrelLength", true);
    case ModField::GunBarrelRadius:   return P.f(M->gun.barrelRadius_m, "barrelRadius", true);
    case ModField::GunFiringArcStart: return P.f(M->gun.firingArcStart_deg, "firingArcStart", false);
    case ModField::GunFiringArcEnd:   return P.f(M->gun.firingArcEnd_deg, "firingArcEnd", false);
    case ModField::GunSlotName:
    case ModField::GunSlotRadius:
    case ModField::GunSlotLength:
    case ModField::GunSlotSpeed:
    case ModField::GunSlotSpreadPar:
    case ModField::GunSlotSpreadPerp:
    case ModField::GunSlotColor:
    case ModField::GunSlotAmmoPerShot:
    case ModField::GunSlotTracerWidth:
    case ModField::GunSlotCapacity: {
        AmmoSlot* s = gunSlot(*M, extra);
        if (!s) { err = "no gun slot"; return false; }
        switch (f) {
        case ModField::GunSlotName:   return P.s(doc, s->ammo.name);
        case ModField::GunSlotRadius: return P.f(s->ammo.projRadius_m, "radius", true);
        case ModField::GunSlotLength: return P.f(s->ammo.projLength_m, "length", true);
        case ModField::GunSlotSpeed:  return P.f(s->ammo.bulletSpeed, "speed", true);
        case ModField::GunSlotSpreadPar:  return P.f(s->ammo.spreadParallel, "spreadParallel", false);
        case ModField::GunSlotSpreadPerp: return P.f(s->ammo.spreadPerp,     "spreadPerp",     false);
        case ModField::GunSlotColor:  return P.c(s->ammo.color);
        case ModField::GunSlotAmmoPerShot: return P.i(s->ammo.ammoPerShot, "ammoPerShot", 1);
        case ModField::GunSlotTracerWidth: return P.f(s->ammo.tracerWidth, "tracerWidth", true);
        case ModField::GunSlotCapacity: return P.i(s->capacity, "capacity", 0);
        default: err = "unsupported"; return false;
        }
    }
    // ── Launcher ──
    case ModField::LauncherCooldown: return P.f(M->launcher.cooldown_s, "cooldown", true);
    // ── Magazine ──
    case ModField::MagSlotCount: {
        if (extra < 0 || extra >= static_cast<int>(M->magazine.slots.size())) return false;
        return P.i(M->magazine.slots[static_cast<size_t>(extra)].count, "count", 0);
    }
    // ── Ciws ──
    case ModField::CiwsCooldown:   return P.f(M->ciws.cooldown_s, "cooldown", true);
    case ModField::CiwsClosingTime: return P.f(M->ciws.closingTime_s, "closingTime", true);
    case ModField::CiwsCapacity:   return P.i(M->ciws.capacity, "capacity", 0);
    case ModField::CiwsRadius:     return P.f(M->ciws.ammo.projRadius_m, "radius", true);
    case ModField::CiwsLength:     return P.f(M->ciws.ammo.projLength_m, "length", true);
    case ModField::CiwsSpeed:      return P.f(M->ciws.ammo.bulletSpeed, "speed", true);
    case ModField::CiwsSpreadPar:  return P.f(M->ciws.ammo.spreadParallel, "spreadParallel", false);
    case ModField::CiwsSpreadPerp: return P.f(M->ciws.ammo.spreadPerp,     "spreadPerp",     false);
    case ModField::CiwsColor:      return P.c(M->ciws.ammo.color);
    case ModField::CiwsPerShot:    return P.i(M->ciws.ammo.ammoPerShot, "ammoPerShot", 1);
    case ModField::CiwsTracerWidth: return P.f(M->ciws.ammo.tracerWidth, "tracerWidth", true);
    case ModField::CiwsRotSpeed:       return P.f(M->ciws.rotSpeed_dps, "rotSpeed", true);
    case ModField::CiwsBarrelLength:   return P.f(M->ciws.barrelLength_m, "barrelLength", true);
    case ModField::CiwsBarrelRadius:   return P.f(M->ciws.barrelRadius_m, "barrelRadius", true);
    case ModField::CiwsFiringArcStart: return P.f(M->ciws.firingArcStart_deg, "firingArcStart", false);
    case ModField::CiwsFiringArcEnd:   return P.f(M->ciws.firingArcEnd_deg, "firingArcEnd", false);
    // ── Tank ──
    case ModField::TankPriority:       return P.i(M->tank.priority, "priority", 0);
    case ModField::TankReserveFraction: return P.f(M->tank.reserveFraction, "reserveFraction", false);
    case ModField::TankRack: {
        if (!P.i(M->tank.rack, "rack", 1)) return false;
        if (M->tank.rack > kTankRackMax) {
            err = "rack count must be 1.." + std::to_string(kTankRackMax);
            return false;
        }
        return true;
    }
    // ── Engine ──
    case ModField::EngineExpansionRatio: return P.f(M->engine.expansionRatio, "expansionRatio", true);
    case ModField::EngineMaxThrust:    return P.f(M->engine.maxThrust_N, "maxThrust", true);
    case ModField::EngineVe:           return P.f(M->engine.exhaustVelocity_mps, "exhaustVelocity", true);
    case ModField::EngineGimbalRate:   return P.f(M->engine.gimbalRate_dps, "gimbalRate", true);
    case ModField::EngineGimbalLimit:  return P.f(M->engine.gimbalLimit_deg, "gimbalLimit", true);
    // ── Rcs ──
    case ModField::RcsThrust: return P.f(M->rcs.thrustPerNozzle_N, "thrustPerNozzle", true);
    case ModField::RcsVe:     return P.f(M->rcs.exhaustVelocity_mps, "exhaustVelocity", true);
    // 枚举/材料/布尔：由 cycle/toggle 按钮处理
    case ModField::Role:  case ModField::Shape:  case ModField::Type:
    case ModField::Material: case ModField::EngineType: case ModField::TankFluid:
    case ModField::RcsFluid: case ModField::RcsNozzleCount:
    case ModField::MagSlotMissile:
    case ModField::GunSlotMaterial: case ModField::CiwsMat:
    case ModField::GunSlotWarhead:
    case ModField::MountDef: case ModField::MagCandidateAdd:
    case ModField::CanCookoff: case ModField::MagCanBeamRiding:
        err = "use button"; return false;
    }
    err = "unsupported field"; return false;
}
