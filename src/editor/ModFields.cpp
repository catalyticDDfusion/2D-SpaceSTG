#include "ModFields.h"
#include "../shipyard/MissileRegistry.h"
#include "../shipyard/ModuleRegistry.h"
#include "../shipyard/ValueParse.h"
#include "../shipyard/VlsLayout.h"
#include "../contract/Material.h"
#include "../system/fluid/Tank.h"
#include <algorithm>
#include <cstring>

// ============================================================
// 字段映射层实现（模型层）：cfg ↔ ModField 双向转换
// ============================================================

namespace {

constexpr ModuleRole kRoles[] = {
    ModuleRole::Hull, ModuleRole::Gun, ModuleRole::Launcher, ModuleRole::Magazine,
    ModuleRole::Ciws, ModuleRole::Tank, ModuleRole::Engine, ModuleRole::Nozzle,
    ModuleRole::Rcs, ModuleRole::RailLauncher, ModuleRole::VerticalLauncher,
};
constexpr const char* kRoleNames[] = {
    "Hull", "Gun", "Launcher", "Magazine", "Ciws", "Tank", "Engine", "Nozzle",
    "Rcs", "RailLauncher", "VerticalLauncher",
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
// 垂发弹射方式（顺序 = VlsLaunchMode）
constexpr VlsLaunchMode kVlsModes[] = {
    VlsLaunchMode::Electromagnetic, VlsLaunchMode::ColdGas, VlsLaunchMode::Pyro,
};
constexpr const char* kVlsModeNames[] = { "Electromagnetic", "ColdGas", "Pyro" };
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

const AmmoSlot* gunSlot(const ShipModule& M, int extra) {
    return (extra >= 0 && extra < static_cast<int>(M.gun.slots.size()))
               ? &M.gun.slots[extra] : nullptr;
}
AmmoSlot* gunSlot(ShipModule& M, int extra) {
    return (extra >= 0 && extra < static_cast<int>(M.gun.slots.size()))
               ? &M.gun.slots[extra] : nullptr;
}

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

std::string colorStr(const sf::Color& c) {
    return std::to_string(static_cast<int>(c.r)) + "," +
           std::to_string(static_cast<int>(c.g)) + "," +
           std::to_string(static_cast<int>(c.b));
}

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

int enumOptionCount(ModField f, const std::vector<const char*>* magCand) {
    switch (f) {
    case ModField::Role:           return static_cast<int>(sizeof(kRoles) / sizeof(kRoles[0]));
    case ModField::Shape:          return static_cast<int>(sizeof(kShapes) / sizeof(kShapes[0]));
    case ModField::Type:           return static_cast<int>(sizeof(kTypes) / sizeof(kTypes[0]));
    case ModField::Material:
    case ModField::StructureMaterial: return static_cast<int>(kMatCount);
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
    case ModField::RailMissile:    return static_cast<int>(MissileRegistry::ids().size());
    case ModField::VlsMode:        return static_cast<int>(sizeof(kVlsModes) / sizeof(kVlsModes[0]));
    case ModField::VlsLoadMissile: return static_cast<int>(MissileRegistry::ids().size());
    case ModField::CiwsWarhead:    return 1 + Warheads::shellPickableCount();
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
    case ModField::Material:
    case ModField::StructureMaterial: {
        const Material* m = materialAt(idx);
        return m ? m->name : "";
    }
    case ModField::EngineType: return kEngineTypeNames[idx];
    case ModField::TankFluid:  return kFluidNames[idx];
    case ModField::RcsFluid:       return kFluidNames[idx];
    case ModField::RcsNozzleCount: return kRcsNozzleCountNames[idx];
    case ModField::MagSlotMissile: return missileIdAt(idx, magCand);
    case ModField::MagCandidateAdd: return missileIdAt(idx, nullptr);   // 候选来源=全局注册表
    case ModField::RailMissile:    return missileIdAt(idx, nullptr);
    case ModField::VlsMode:        return kVlsModeNames[idx];
    case ModField::VlsLoadMissile: return missileIdAt(idx, nullptr);
    case ModField::CiwsWarhead: {
        if (idx <= 0) return "(none)";
        const WarheadDef* w = Warheads::shellPickableAt(idx - 1);
        return w ? w->name : "";
    }
    case ModField::GunSlotWarhead: {
        if (idx <= 0) return "(none)";                    // 0 = 无弹头
        const WarheadDef* w = Warheads::shellPickableAt(idx - 1);
        return w ? w->name : "";
    }
    case ModField::MountDef:   return ModuleRegistry::displayName(static_cast<size_t>(idx));
    case ModField::GunSlotMaterial:
    case ModField::CiwsMat: {
        const Material* m = materialAt(idx);
        return m ? m->name : "";
    }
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
    case ModField::StructureMaterial: return idxOfMat(M.geom.attachment.material);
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
    case ModField::CiwsWarhead: {
        const int i = Warheads::shellPickableIndex(M.ciws.ammo.warhead());
        return i < 0 ? 0 : i + 1;
    }
    case ModField::RailMissile: {
        if (!M.rail.missileId) return 0;
        const auto& ids = MissileRegistry::ids();
        for (size_t i = 0; i < ids.size(); ++i)
            if (ids[i] == M.rail.missileId) return static_cast<int>(i);
        return 0;
    }
    case ModField::VlsMode:        return idxOf(M.vls.mode, kVlsModes);
    case ModField::VlsLoadMissile: {
        if (extra < 0 || extra >= static_cast<int>(M.vls.load.size())) return 0;
        return missileIndexOf(M.vls.load[static_cast<size_t>(extra)].missileId, nullptr);
    }
    default: return 0;
    }
}
bool enumApplyIndex(ShipModule& M, ModField f, int extra, int idx,
                    const std::vector<const char*>* magCand) {
    switch (f) {
    case ModField::Role:
        M.role = kRoles[idx];
        // 只有炮塔/倾斜发射器支持附带结构；改到其他角色时关闭，避免隐藏数据继续参与装甲。
        if (M.role != ModuleRole::Gun && M.role != ModuleRole::Ciws &&
            M.role != ModuleRole::RailLauncher)
            M.geom.attachment.enabled = false;
        return true;
    case ModField::Shape:      M.geom.shape = kShapes[idx]; return false;
    case ModField::Type:       M.geom.type = kTypes[idx]; return false;
    case ModField::Material:   M.geom.material = kMaterials[idx]; return false;
    case ModField::StructureMaterial: M.geom.attachment.material = kMaterials[idx]; return false;
    case ModField::EngineType: M.engine.type = kEngineTypes[idx]; return true;
    case ModField::TankFluid:  M.tank.fluid = kFluids[idx]; return true;
    case ModField::RcsFluid:       M.rcs.fluid = kFluids[idx]; return false;
    case ModField::RcsNozzleCount: M.rcs.nozzleCount = std::clamp(idx + 1, 1, 3); return false;
    case ModField::MountDef: {   // 只改挂载键；整块重新解析由 ModuleEditor 负责
        const auto& ids = ModuleRegistry::ids();
        if (idx < 0 || idx >= static_cast<int>(ids.size())) return false;
        // ★ 指向 m_order 元素；仅作过渡值，调用方（ModuleEditor::applyMountDef）
        //   随即用 resolveOne 整块覆盖 *M，不能把该指针存进文档长期使用。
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
        s.ammo      = *def;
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
    case ModField::CiwsWarhead: {
        const WarheadDef* w = (idx <= 0) ? nullptr : Warheads::shellPickableAt(idx - 1);
        M.ciws.ammo.warheadId = w ? w->name : nullptr;
        return false;
    }
    case ModField::RailMissile: {
        const auto& ids = MissileRegistry::ids();
        if (idx < 0 || idx >= static_cast<int>(ids.size())) return false;
        const MissileAmmoType* def = MissileRegistry::get(ids[static_cast<size_t>(idx)].c_str());
        if (!def) return false;
        M.rail.missileId = def->id;
        M.rail.ammo      = *def;
        return false;
    }
    case ModField::VlsMode: {
        if (idx < 0 || idx >= static_cast<int>(sizeof(kVlsModes) / sizeof(kVlsModes[0]))) return false;
        M.vls.mode = kVlsModes[idx];
        return true;   // 层数随弹射方式变 → 重排后数量会被截断，需重建行
    }
    case ModField::VlsLoadMissile: {
        if (extra < 0 || extra >= static_cast<int>(M.vls.load.size())) return false;
        const auto& ids = MissileRegistry::ids();
        if (idx < 0 || idx >= static_cast<int>(ids.size())) return false;
        const MissileAmmoType* def = MissileRegistry::get(ids[static_cast<size_t>(idx)].c_str());
        if (!def) return false;
        VlsLoadSlot& s = M.vls.load[static_cast<size_t>(extra)];
        s.missileId = def->id;
        s.ammo      = *def;
        return true;   // 换弹种 → 单坑容量变 → 重建行刷新实际容纳量
    }
    default: return false;
    }
}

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

    // 垂发：长/宽由槽数反推（hw/hh 是派生量），并切换本体朝向/吸附方式。
    if (M.role == ModuleRole::VerticalLauncher) {
        VlsLayout::SyncModule(M);
    } else {
        M.geom.bodyPositiveY = false;
        M.geom.snap          = ModuleSnap::EdgeFlush;
    }
}

std::string modFieldString(const ShipConfigIO::ShipDocument& doc, int mi,
                           ModField f, int extra) {
    const ShipModule* M = modAt(doc, mi);
    if (!M) return "";
    switch (f) {
    case ModField::Name:      return M->geom.name ? M->geom.name : "";
    case ModField::MountDef:  return M->geom.name ? M->geom.name : "";
    case ModField::Role:      return eName(M->role, kRoles, kRoleNames);
    case ModField::Shape:     return eName(M->geom.shape, kShapes, kShapeNames);
    case ModField::Cx:        return ValueParse::formatFloat(M->geom.cx);
    case ModField::Cy:        return ValueParse::formatFloat(M->geom.cy);
    case ModField::Rotation:  return ValueParse::formatFloat(M->geom.rotation_deg);
    case ModField::Mirror:    return M->mirror ? "on" : "off";
    case ModField::Hw:        return ValueParse::formatFloat(M->geom.hw);
    case ModField::Hh:        return ValueParse::formatFloat(M->geom.hh);
    case ModField::BottomHW:  return ValueParse::formatFloat(M->geom.bottomHW);
    case ModField::Material:  return materialNameStr(M->geom.material);
    case ModField::Thickness: return ValueParse::formatFloat(M->geom.thickness);
    case ModField::Color:     return colorStr(M->geom.color);
    case ModField::Type:      return eName(M->geom.type, kTypes, kTypeNames);
    case ModField::CanCookoff: return M->canCookoff ? "true" : "false";
    case ModField::StructureEnabled:   return M->geom.attachment.enabled ? "on" : "off";
    case ModField::StructureWidth:     return ValueParse::formatFloat(M->geom.attachment.width_m);
    case ModField::StructureLength:    return ValueParse::formatFloat(M->geom.attachment.length_m);
    case ModField::StructureOffset:    return ValueParse::formatFloat(M->geom.attachment.offset_m);
    case ModField::StructureMaterial:  return materialNameStr(M->geom.attachment.material);
    case ModField::StructureThickness: return ValueParse::formatFloat(M->geom.attachment.thickness_m);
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
    case ModField::LauncherCooldown: return ValueParse::formatFloat(M->launcher.cooldown_s);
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
    case ModField::CiwsCooldown:   return ValueParse::formatFloat(M->ciws.cooldown_s);
    case ModField::CiwsName:       return M->ciws.ammo.name ? M->ciws.ammo.name : "";
    case ModField::CiwsWarhead:    return M->ciws.ammo.warheadId ? M->ciws.ammo.warheadId : "";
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
    case ModField::TankFluid:          return eName(M->tank.fluid, kFluids, kFluidNames);
    case ModField::TankPriority:       return std::to_string(M->tank.priority);
    case ModField::TankReserveFraction: return ValueParse::formatFloat(M->tank.reserveFraction);
    case ModField::TankRack:           return std::to_string(M->tank.rack);
    case ModField::EngineType:         return eName(M->engine.type, kEngineTypes, kEngineTypeNames);
    case ModField::EngineExpansionRatio: return ValueParse::formatFloat(M->engine.expansionRatio);
    case ModField::EngineMaxThrust:    return ValueParse::formatFloat(M->engine.maxThrust_N);
    case ModField::EngineVe:           return ValueParse::formatFloat(M->engine.exhaustVelocity_mps);
    case ModField::EngineGimbalRate:   return ValueParse::formatFloat(M->engine.gimbalRate_dps);
    case ModField::EngineGimbalLimit:  return ValueParse::formatFloat(M->engine.gimbalLimit_deg);
    case ModField::RcsThrust:      return ValueParse::formatFloat(M->rcs.thrustPerNozzle_N);
    case ModField::RcsVe:          return ValueParse::formatFloat(M->rcs.exhaustVelocity_mps);
    case ModField::RcsFluid:       return eName(M->rcs.fluid, kFluids, kFluidNames);
    case ModField::RcsNozzleCount: return std::to_string(std::clamp(M->rcs.nozzleCount, 1, 3));
    case ModField::RailMissile:      return M->rail.missileId ? M->rail.missileId : "";
    case ModField::RailCooldown:     return ValueParse::formatFloat(M->rail.cooldown_s);
    case ModField::RailLaunchSpeed:  return ValueParse::formatFloat(M->rail.launchSpeed_mps);
    case ModField::RailReloadTime:   return ValueParse::formatFloat(M->rail.reloadTime_s);
    case ModField::RailReloads:      return std::to_string(M->rail.reloads);
    case ModField::RailTubesAcross:  return std::to_string(M->rail.tubesAcross);
    case ModField::RailRows:         return std::to_string(M->rail.rows);
    case ModField::RailLength:       return ValueParse::formatFloat(M->rail.railLength_m);
    case ModField::RailHalfWidth:    return ValueParse::formatFloat(M->rail.railHalfWidth_m);
    case ModField::RailRotSpeed:     return ValueParse::formatFloat(M->rail.rotSpeed_dps);
    case ModField::RailFiringArcStart: return ValueParse::formatFloat(M->rail.firingArcStart_deg);
    case ModField::RailFiringArcEnd:   return ValueParse::formatFloat(M->rail.firingArcEnd_deg);
    case ModField::ThicknessFront:     return ValueParse::formatFloat(M->geom.thicknessFront);
    case ModField::VlsCellsAcross:     return std::to_string(M->vls.cellsAcross);
    case ModField::VlsCellsDeep:       return std::to_string(M->vls.cellsDeep);
    case ModField::VlsCellWidth:       return ValueParse::formatFloat(M->vls.cellWidth_m);
    case ModField::VlsCellDepth:       return ValueParse::formatFloat(M->vls.cellDepth_m);
    case ModField::VlsMode:            return eName(M->vls.mode, kVlsModes, kVlsModeNames);
    case ModField::VlsCooldown:        return ValueParse::formatFloat(M->vls.cooldown_s);
    case ModField::VlsLoadMissile:
    case ModField::VlsLoadCount: {
        if (extra < 0 || extra >= static_cast<int>(M->vls.load.size())) return "";
        const VlsLoadSlot& s = M->vls.load[static_cast<size_t>(extra)];
        switch (f) {
        case ModField::VlsLoadMissile: return s.missileId ? s.missileId : "";
        case ModField::VlsLoadCount:   return std::to_string(s.count);
        default: return "";
        }
    }
    }
    return "";
}

bool applyModField(ShipConfigIO::ShipDocument& doc, int mi, ModField f, int extra,
                   const std::string& text, std::string& err) {
    ShipModule* M = modAt(doc, mi);
    if (!M) { err = "no module"; return false; }
    FieldParser P{ text, err };

    switch (f) {
    case ModField::Name:      return P.s(doc, M->geom.name);
    case ModField::Cx:        return P.f(M->geom.cx, "cx", false);
    case ModField::Cy:        return P.f(M->geom.cy, "cy", false);
    case ModField::Rotation:  return P.f(M->geom.rotation_deg, "rotation", false);
    case ModField::Mirror: {
        bool b;
        if (!ValueParse::parseBool(text, b)) { err = "invalid mirror"; return false; }
        M->mirror = b;
        return true;
    }
    case ModField::Hw:        return P.f(M->geom.hw, "hw", true);
    case ModField::Hh:        return P.f(M->geom.hh, "hh", true);
    case ModField::BottomHW:  return P.f(M->geom.bottomHW, "bottomHW", true);
    case ModField::Thickness: return P.f(M->geom.thickness, "thickness", true);
    case ModField::StructureEnabled: {
        bool b;
        if (!ValueParse::parseBool(text, b)) { err = "invalid structure"; return false; }
        M->geom.attachment.enabled = b;
        return true;
    }
    case ModField::StructureWidth:     return P.f(M->geom.attachment.width_m, "structureWidth", true);
    case ModField::StructureLength:    return P.f(M->geom.attachment.length_m, "structureLength", true);
    case ModField::StructureOffset:    return P.f(M->geom.attachment.offset_m, "structureOffset", false);
    case ModField::StructureThickness: return P.f(M->geom.attachment.thickness_m, "structureThickness", true);
    case ModField::Color:     return P.c(M->geom.color);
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
    case ModField::LauncherCooldown: return P.f(M->launcher.cooldown_s, "cooldown", true);
    case ModField::MagSlotCount: {
        if (extra < 0 || extra >= static_cast<int>(M->magazine.slots.size())) return false;
        return P.i(M->magazine.slots[static_cast<size_t>(extra)].count, "count", 0);
    }
    case ModField::CiwsCooldown:   return P.f(M->ciws.cooldown_s, "cooldown", true);
    case ModField::CiwsName:       return P.s(doc, M->ciws.ammo.name);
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
    case ModField::EngineExpansionRatio: return P.f(M->engine.expansionRatio, "expansionRatio", true);
    case ModField::EngineMaxThrust:    return P.f(M->engine.maxThrust_N, "maxThrust", true);
    case ModField::EngineVe:           return P.f(M->engine.exhaustVelocity_mps, "exhaustVelocity", true);
    case ModField::EngineGimbalRate:   return P.f(M->engine.gimbalRate_dps, "gimbalRate", true);
    case ModField::EngineGimbalLimit:  return P.f(M->engine.gimbalLimit_deg, "gimbalLimit", true);
    case ModField::RcsThrust: return P.f(M->rcs.thrustPerNozzle_N, "thrustPerNozzle", true);
    case ModField::RcsVe:     return P.f(M->rcs.exhaustVelocity_mps, "exhaustVelocity", true);
    case ModField::RailCooldown:    return P.f(M->rail.cooldown_s, "cooldown", true);
    case ModField::RailLaunchSpeed: return P.f(M->rail.launchSpeed_mps, "launchSpeed", false);
    case ModField::RailReloadTime:  return P.f(M->rail.reloadTime_s, "reloadTime", false);
    case ModField::RailReloads:     return P.i(M->rail.reloads, "reloads", 0);
    case ModField::RailTubesAcross: return P.i(M->rail.tubesAcross, "tubesAcross", 1);
    case ModField::RailRows:        return P.i(M->rail.rows, "rows", 1);
    case ModField::RailLength:      return P.f(M->rail.railLength_m, "railLength", true);
    case ModField::RailHalfWidth:   return P.f(M->rail.railHalfWidth_m, "railHalfWidth", true);
    case ModField::RailRotSpeed:    return P.f(M->rail.rotSpeed_dps, "rotSpeed", true);
    case ModField::RailFiringArcStart: return P.f(M->rail.firingArcStart_deg, "firingArcStart", false);
    case ModField::RailFiringArcEnd:   return P.f(M->rail.firingArcEnd_deg, "firingArcEnd", false);
    case ModField::ThicknessFront:     return P.f(M->geom.thicknessFront, "thicknessFront", false);
    case ModField::VlsCellsAcross:     return P.i(M->vls.cellsAcross, "cellsAcross", 1);
    case ModField::VlsCellsDeep:       return P.i(M->vls.cellsDeep, "cellsDeep", 1);
    case ModField::VlsCellWidth:       return P.f(M->vls.cellWidth_m, "cellWidth", true);
    case ModField::VlsCellDepth:       return P.f(M->vls.cellDepth_m, "cellDepth", true);
    case ModField::VlsCooldown:        return P.f(M->vls.cooldown_s, "cooldown", true);
    case ModField::VlsLoadCount: {
        if (extra < 0 || extra >= static_cast<int>(M->vls.load.size())) return false;
        return P.i(M->vls.load[static_cast<size_t>(extra)].count, "count", 0);
    }
    case ModField::Role:  case ModField::Shape:  case ModField::Type:
    case ModField::Material: case ModField::EngineType: case ModField::TankFluid:
    case ModField::RcsFluid: case ModField::RcsNozzleCount:
    case ModField::MagSlotMissile:
    case ModField::GunSlotMaterial: case ModField::CiwsMat:
    case ModField::GunSlotWarhead:
    case ModField::CiwsWarhead:
    case ModField::RailMissile:
    case ModField::VlsMode:
    case ModField::VlsLoadMissile:
    case ModField::MountDef: case ModField::MagCandidateAdd:
    case ModField::CanCookoff: case ModField::MagCanBeamRiding:
        err = "use button"; return false;
    }
    err = "unsupported field"; return false;
}
