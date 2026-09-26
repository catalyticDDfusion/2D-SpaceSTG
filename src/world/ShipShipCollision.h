#pragma once
#include <vector>

class Body;

// ============================================================
// 船-船撞击：甲片求交 + 冲量分配 (物理, 原 PlayingState::processShipCollisions)
// ============================================================
// 简单版：每个碰撞(一次船-船撞击事件)在接触点对两船施加
// 大小 = 接触点相对速度 × 4e5 的冲量，方向沿接近相对速度（把两船对称推开）。
// ★ 相对速度 = v_cm + ω×(接触点−质心)：自转与平动同时计入。
// 逐对甲片求交聚合所有接触点，只施加一次冲量（防多板叠加爆炸），
// 但每对命中甲片各自扣减碰撞韧性（耗尽 → 整板塌 → 模块摧毁）。
// ★ 对称架构：全局收集存活舰船 → O(n²) 无序对检测（等值阵营门）→ 只读构建
//   ContactManifold → 对称冲量+塌板 → 物理阶段末统一销毁（由调用方 entityCleanup::run，render 之前）。任何 pass 不 erase。
//
// bodies: 帧内全部存活的可碰撞 Body（玩家/敌/残骸，经 getCollisionType 判同阵营跳过）。
//         元素为非常量 Body*（函数对其施力/塌板），vector 本身只读不增删。
// playerInvincible: true → 玩家(ownerType 0)仍吃碰撞冲量，但装甲韧性/塌板全免。
void resolveShipShipCollisions(const std::vector<Body*>& bodies, float dt,
                               bool playerInvincible);
