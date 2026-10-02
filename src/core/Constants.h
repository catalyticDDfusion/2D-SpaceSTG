#pragma once

// ============================================================
// Constants — 全项目共享的通用常量（数学 / 物理）
// ============================================================
// 单一来源：任何模块需要 π / 2π 都从这里取。
//   ✗ 不要再写 constexpr float kPI = 3.14159265f;（本地副本）
//   ✗ 不要再在算式里内联 3.14159265f（字面量副本）
// 排查"哪些地方在用 π"只需 grep Const::PI。
//
// 精度：游戏内物理/渲染全程 float，故此处统一为 float。
//   addon/fusion 是可独立编译的物理模块、自带 double 常量表（fusion.hpp），
//   不引用本文件（见 fusion.md 的 UPPER_SNAKE 约定）。
//
// 用法：Const::PI（显式限定，便于检索；不要 using namespace）
// ============================================================
namespace Const {

constexpr float PI     = 3.14159265f;  // π
constexpr float TWO_PI = 6.28318531f;  // 2π（角度归一化用）

// ── 聚变燃料（氘）能量密度 ──
// 用途：反应堆栏位“聚变放能率”图 —— 理论放能上限 = 本常数 × 氘流率(kg/s)。
// 算法：D–D 全链（只进氘，T / ³He 由 D–D 自生后再烧）——
//   ① D+D→T+p      4.03 MeV / 2 个 D
//   ② D+D→³He+n    3.27 MeV / 2 个 D
//   ③ D+T→⁴He+n   17.6  MeV / 1 个 D
//   ④ D+³He→⁴He+p 18.3  MeV / 1 个 D
//   四式各取一轮 ⇒ 共摸 6 个 D、放 43.2 MeV ⇒ 7.2 MeV / 个 D
//   换算：(7.2 × 1.602176634e-13 J/MeV) ÷ (2.014101778 × 1.66053906660e-27 kg)
//       = 3.449e14 J/kg
//   （反应能量表来源：addon/fusion/fusion.hpp 的 E_DD1 / E_DD2 / E_DT / E_DHe3）
inline constexpr double E_D_FUSION_Jpkg = 3.449e14;  // J/kg（每 kg 氘完全聚变的理论放能）

} // namespace Const
