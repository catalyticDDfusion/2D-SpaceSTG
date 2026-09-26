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
    // 挂载实例：挂载键（模块定义名）下拉 —— 选项来自 ModuleRegistry::names()
    MountDef,
    // Gun
    GunCooldown,
    GunRotSpeed, GunBarrelLength, GunBarrelRadius, GunFiringArcStart, GunFiringArcEnd,
    GunSlotName, GunSlotMaterial, GunSlotRadius, GunSlotLength, GunSlotSpeed,
    GunSlotSpreadPar, GunSlotSpreadPerp,
    GunSlotColor, GunSlotAmmoPerShot, GunSlotTracerWidth, GunSlotCapacity,
    // 弹头：名字下拉（选项 = 硬编码表 Warheads 里 usableOnShell 的项；下拉索引 0 = 无弹头）
    GunSlotWarhead,
    // Launcher
    LauncherCooldown,
    // Magazine
    MagCanBeamRiding,
    MagCandidateAdd,   // 定义：追加候选弹种（下拉选项 = MissileRegistry::ids()）
    MagSlotMissile, MagSlotCount,   // 槽级：弹种 id 下拉 + 数量 (extra=槽)
    // 注：弹架不声明任务（任务归属是弹种的使用建议 MissileAmmoType::roles）；
    //     弹种参数（导引率/引信/近炸距离）也不在编辑器暴露 —— 它们定义在弹种里。
    // Ciws
    CiwsCooldown, CiwsClosingTime, CiwsCapacity,
    CiwsMat, CiwsRadius, CiwsLength, CiwsSpeed, CiwsSpreadPar, CiwsSpreadPerp,
    CiwsColor, CiwsPerShot, CiwsTracerWidth,
    CiwsRotSpeed, CiwsBarrelLength, CiwsBarrelRadius, CiwsFiringArcStart, CiwsFiringArcEnd,
    // Tank
    TankFluid, TankPriority, TankReserveFraction, TankRack,
    // Engine
    EngineType, EngineExpansionRatio, EngineMaxThrust, EngineVe,
    EngineGimbalRate, EngineGimbalLimit,
    // Rcs（姿控喷口）：单口推力 / 排气速度 / 工质 / 喷口数量
    RcsThrust, RcsVe, RcsFluid, RcsNozzleCount,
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
// magCand：弹种下拉的候选清单（挂载编辑器传所属定义的 candidates；
// 为空/nullptr 时回退全局 MissileRegistry::ids()）。
int     enumOptionCount(ModField f, const std::vector<const char*>* magCand = nullptr);
const char* enumOptionName(ModField f, int idx, const std::vector<const char*>* magCand = nullptr);
int     enumCurrentIndex(const ShipModule& M, ModField f, int extra,
                         const std::vector<const char*>* magCand = nullptr);
bool    enumApplyIndex(ShipModule& M, ModField f, int extra, int idx,
                       const std::vector<const char*>* magCand = nullptr);  // true = 行结构变化需重建

// ── cfg 当前值 → 规范字符串 ──
std::string modFieldString(const ShipConfigIO::ShipDocument& doc, int mi, ModField f, int extra);

// ── 提交文本 → 写回 cfg；false 时 err 描述错误 ──
bool applyModField(ShipConfigIO::ShipDocument& doc, int mi, ModField f, int extra,
                   const std::string& text, std::string& err);

// ── 推导量同步（与 ShipHardware::Build 装配一致）──
void syncDerivedModule(ShipModule& M);
