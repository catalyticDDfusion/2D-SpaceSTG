#pragma once
#include "../shipyard/ShipConfig.h"
#include "../shipyard/ShipConfigIO.h"
#include <SFML/Graphics/Color.hpp>
#include <string>

// ============================================================
// ModFields — 模块编辑器"字段映射层"（纯数据转换，不含 SFML 控件）
// ============================================================
// 职责：在 ShipConfig (cfg) 与编辑器字段 (ModField) 之间的双向转换 ——
//   * cfg → 规范字符串  (modFieldString)
//   * 文本 → cfg 写回   (applyModField)
//   * 枚举下拉：选项数/名称/当前下标/应用选择 (enumOptionCount/Name/CurrentIndex/ApplyIndex)
//   * 枚举序表（与 ShipConfigIO 的枚举表同源，单一来源）
// 这是从 EditorState 抽出的模型层：EditorState 只负责 UI 编排。
// ============================================================

// ── 模块编辑器字段：cfg 里的每个可编辑量 ──
enum class ModField : uint8_t {
    Name, Role, Shape, Cx, Cy, Rotation, Mirror, Hw, Hh, BottomHW, Material, Thickness, Color, Type, CanCookoff,
    // 炮塔/倾斜发射器附带的矩形弹药库/旋转结构（独立材质/厚度）
    StructureEnabled, StructureWidth, StructureLength, StructureOffset,
    StructureMaterial, StructureThickness,
    MountDef,
    GunCooldown,
    GunRotSpeed, GunBarrelLength, GunBarrelRadius, GunFiringArcStart, GunFiringArcEnd,
    GunSlotName, GunSlotMaterial, GunSlotRadius, GunSlotLength, GunSlotSpeed,
    GunSlotSpreadPar, GunSlotSpreadPerp,
    GunSlotColor, GunSlotAmmoPerShot, GunSlotTracerWidth, GunSlotCapacity,
    GunSlotWarhead,
    LauncherCooldown,
    MagCanBeamRiding,
    MagCandidateAdd,   // 定义：追加候选弹种（下拉选项 = MissileRegistry::ids()）
    MagSlotMissile, MagSlotCount,   // 槽级：弹种 id 下拉 + 数量 (extra=槽)
    CiwsCooldown, CiwsClosingTime, CiwsCapacity,
    CiwsMat, CiwsRadius, CiwsLength, CiwsSpeed, CiwsSpreadPar, CiwsSpreadPerp,
    CiwsColor, CiwsPerShot, CiwsTracerWidth,
    CiwsRotSpeed, CiwsBarrelLength, CiwsBarrelRadius, CiwsFiringArcStart, CiwsFiringArcEnd,
    TankFluid, TankPriority, TankReserveFraction, TankRack,
    EngineType, EngineExpansionRatio, EngineMaxThrust, EngineVe,
    EngineGimbalRate, EngineGimbalLimit,
    RcsThrust, RcsVe, RcsFluid, RcsNozzleCount,
    // 倾斜发射架
    RailMissile, RailCooldown, RailLaunchSpeed, RailReloadTime,
    RailReloads,
    RailTubesAcross, RailRows, RailLength, RailHalfWidth,
    RailRotSpeed, RailFiringArcStart, RailFiringArcEnd,
    // 近防炮单弹种
    CiwsName, CiwsWarhead,
};
struct ModFieldKey {
    int      module = -1;
    ModField field  = ModField::Name;
    int      extra  = -1;   // 弹药槽下标等
};

int materialCount();
const Material* materialAt(int idx);

ShipModule* modAt(ShipConfigIO::ShipDocument& doc, int mi);
const ShipModule* modAt(const ShipConfigIO::ShipDocument& doc, int mi);
const char* dupString(ShipConfigIO::ShipDocument& doc, const std::string& s);

int     enumOptionCount(ModField f, const std::vector<const char*>* magCand = nullptr);
const char* enumOptionName(ModField f, int idx, const std::vector<const char*>* magCand = nullptr);
int     enumCurrentIndex(const ShipModule& M, ModField f, int extra,
                         const std::vector<const char*>* magCand = nullptr);
bool    enumApplyIndex(ShipModule& M, ModField f, int extra, int idx,
                       const std::vector<const char*>* magCand = nullptr);  // true = 行结构变化需重建

std::string modFieldString(const ShipConfigIO::ShipDocument& doc, int mi, ModField f, int extra);

bool applyModField(ShipConfigIO::ShipDocument& doc, int mi, ModField f, int extra,
                   const std::string& text, std::string& err);

void syncDerivedModule(ShipModule& M);
