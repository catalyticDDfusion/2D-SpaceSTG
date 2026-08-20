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
    // 通用（所有角色）
    Name, Role, Shape, Cx, Cy, Rotation, Hw, Hh, BottomHW, Material, Thickness, Color, Type, CanCookoff,
    // Gun
    GunCooldown,
    GunRotSpeed, GunBarrelLength, GunBarrelRadius, GunFiringArcStart, GunFiringArcEnd,
    GunSlotName, GunSlotMaterial, GunSlotRadius, GunSlotLength, GunSlotSpeed,
    GunSlotColor, GunSlotAmmoPerShot, GunSlotTracerWidth, GunSlotCapacity,
    // Launcher
    LauncherCooldown,
    // Magazine
    MagMission, MagCanBeamRiding,
    MagSlotMissile, MagSlotCount, MagSlotNavGain,   // 槽级：弹种 id 下拉 + 数量 + 导引率 (extra=槽)
    MagSlotFuze, MagSlotProxDist, MagSlotContactStandoff,  // 槽级：引信模式 + 近炸炸高 + 碰炸炸距 (extra=槽)
    // Ciws
    CiwsCooldown, CiwsClosingTime, CiwsCapacity,
    CiwsMat, CiwsRadius, CiwsLength, CiwsSpeed, CiwsColor, CiwsPerShot, CiwsTracerWidth,
    CiwsRotSpeed, CiwsBarrelLength, CiwsBarrelRadius, CiwsFiringArcStart, CiwsFiringArcEnd,
    // Tank
    TankFluid, TankPriority, TankReserveFraction,
    // Engine
    EngineType, EngineExpansionRatio, EngineMaxThrust, EngineVe,
};
struct ModFieldKey {
    int      module = -1;
    ModField field  = ModField::Name;
    int      extra  = -1;   // 弹药槽下标等
};

// ── 枚举序表（单一来源：editor 下拉 + 显示共用；与 ShipConfigIO 枚举值序一致）──
namespace ModEnumTables {
// 材料（顺序须与 ShipConfigIO / Material.h 一致）
inline constexpr const char* kMaterialNames[] = { "Steel", "Tungsten", "Aluminum", "Titanium" };
}

// ── 文档访问 / 字符串池 ──
ShipModule* modAt(ShipConfigIO::ShipDocument& doc, int mi);
const ShipModule* modAt(const ShipConfigIO::ShipDocument& doc, int mi);
const char* dupString(ShipConfigIO::ShipDocument& doc, const std::string& s);

// ── 下拉菜单选项表 ──
int     enumOptionCount(ModField f);
const char* enumOptionName(ModField f, int idx);
int     enumCurrentIndex(const ShipModule& M, ModField f, int extra);
bool    enumApplyIndex(ShipModule& M, ModField f, int extra, int idx);  // true = 行结构变化需重建

// ── cfg 当前值 → 规范字符串 ──
std::string modFieldString(const ShipConfigIO::ShipDocument& doc, int mi, ModField f, int extra);

// ── 提交文本 → 写回 cfg；false 时 err 描述错误 ──
bool applyModField(ShipConfigIO::ShipDocument& doc, int mi, ModField f, int extra,
                   const std::string& text, std::string& err);

// ── 推导量同步（与 ShipHardware::Build 装配一致）──
void syncDerivedModule(ShipModule& M);
