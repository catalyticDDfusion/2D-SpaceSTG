#pragma once

// ============================================================
// Constants — 全项目共享的通用数学常量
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

} // namespace Const
