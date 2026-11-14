#pragma once
#include "../system/armor/ArmorSystem.h"
#include "../shipyard/ShipHardware.h"
#include <array>

// ============================================================
// LevelResult — 关卡结算统计（纯数据 + 采集函数）
// ============================================================

namespace Levels {

// ── 外壳甲片战损 ──
// ★ 只算外壳甲片(moduleId == -1)。模块甲片不进这里 —— 模块损伤由下面的
//   ModuleStats 单独表达，同一块损伤不在两处重复计数。
//   "存活"沿用 ArmorPlate::IsDestroyed()（块毁率 > 75%）。
struct PlateStats {
    int total = 0;   // 外壳甲片总数
    int alive = 0;   // 其中未摧毁
};

// ── 模块存活（按 ModuleType 分档）──
// 下标 = static_cast<int>(ModuleType)，0..6 依次为
// Structure / Attack / PowerGen / PowerStorage / Crew / Propulsion / Ammo。
constexpr int kModuleTypeCount = 7;

struct ModuleStats {
    std::array<int, kModuleTypeCount> total{};
    std::array<int, kModuleTypeCount> alive{};

    int totalAll() const;   // Σ 各档（想要单一总比例时用这两个）
    int aliveAll() const;
};

// ── 一方的战损合计（玩家一方 = 1 艘；敌方一方 = 多艘累加）──
struct SideStats {
    PlateStats  plates;
    ModuleStats modules;

    // 弹药投送量 = Σ(装填量 − 当前余量)：由状态反推，不靠计数器累加。
    // 依据：Gun::reload() 与 MissileMagazine::reloadAt() 全项目零调用 →
    //       余量只减不增，"容量 − 余量"恒等于累计消耗。
    // ★ 单位是【弹丸发数 / 导弹枚数】，不是"开火次数" —— AmmoType::ammoPerShot
    //   可能 > 1，一次扳机会扣掉多发。
    int roundsFired      = 0;   // 炮弹消耗发数（主炮 + CIWS）
    int missilesLaunched = 0;   // 导弹消耗枚数
};

// ── 一局的全部结算数据 ──
struct LevelResult {
    int   levelId   = 0;
    float elapsed_s = 0.f;   // 模拟时间累计（暂停期间本状态不更新 → 暂停天然不计）
    SideStats player;
    SideStats enemy;
};

SideStats sampleSide(const ArmorSystem& armor, const ShipHardware& hw);

void accumulate(SideStats& acc, const SideStats& src);

}  // namespace Levels
