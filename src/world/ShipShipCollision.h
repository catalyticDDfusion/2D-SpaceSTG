#pragma once
#include <vector>

class Body;

// ============================================================
// 船-船撞击：甲片求交 + 冲量分配 (物理)
// ============================================================
// ★ 相对速度 = v_cm + ω×(接触点−质心)：自转与平动同时计入。
// ★ 对称架构：全局收集可碰撞舰船（含残骸）→ O(n²) 无序对检测（等值阵营门）→ 只读构建
//   ContactManifold → 对称冲量+塌板 → 物理阶段末统一销毁（由调用方 entityCleanup::run，render 之前）。任何 pass 不 erase。
//
// bodies: 帧内全部可碰撞 Body（含残骸；经 getCollisionType 判同阵营跳过）。
//         元素为非常量 Body*（函数对其施力/塌板），vector 本身只读不增删。
void resolveShipShipCollisions(const std::vector<Body*>& bodies);
