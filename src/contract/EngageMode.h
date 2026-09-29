#pragma once
#include <cstdint>

// ============================================================
// EngageMode / WeaponGroup — 武器组交战模式（UI 三态按钮 → cmd → sim 的契约）
// ============================================================
// 每个武器组一个模式，默认 Auto。三态语义：
//   Manual 手动：只用【点名弹种 / 点名槽】；打空 → 不再发射（主炮即停火）
//   Auto   自动：优先点名弹种；打空 → 兜底（导弹按 priorityOf 顺延；火炮按槽序循环切）
//   Off    关闭：该武器组【完全不开火】（含火控自动发射；已入队的订单也会被丢弃）
//
// ★ 归 contract/ 而不是 ui/ 或 cmd/：ui（按钮显示）与 cmd/sim（执行）两边都要它。
// ============================================================
enum class EngageMode : std::uint8_t {
    Manual = 0,
    Auto   = 1,   // 默认
    Off    = 2,
};

// 四个武器组（顺序 = 面板列序；用于寻址 ShipHardware::weaponModes[] 与 UICommand 载荷）
enum class WeaponGroup : std::uint8_t {
    Gun         = 0,   // 主炮（全部主炮共用一个模式）
    AntiShip    = 1,   // 反舰弹（含 C 键批次与火控自动批次）
    Interceptor = 2,   // 拦截弹（本来就是自动发射，模式只限制弹种 / 开关）
    Ciws        = 3,   // 近防炮
};

constexpr int kWeaponGroupCount = 4;

inline int weaponGroupIndex(WeaponGroup g) { return static_cast<int>(g); }
