#pragma once
#include <vector>
#include <algorithm>
#include <iostream>
#include <cstdint>
#include "Armor.h"
#include "Bullet.h"
#include "MathUtils.h"

/// @brief 碰撞命中信息（可安全跨帧持有，不含悬垂引用）
struct HitInfo
{
    Armor*       armor               = nullptr;   // 被命中的装甲
    int          plateIndex          = -1;        // 甲片索引
    int          moduleId            = -1;        // -1=外壳, >=0=模块 ID
    bool         moduleDestroyed     = false;     // 本次命中导致整模块销毁
    sf::Vector2f localPoint;                      // 本地坐标交点
    sf::Vector2f worldPoint;                      // 世界坐标交点
    float        hitTime             = 0.0f;      // 命中时刻 t（秒）
    int          remainingPenetration = 0;        // 本次命中后剩余穿甲等级
    Bullet*      bullet              = nullptr;   // 子弹引用（仅本帧有效）
};

/// @brief 两阶段碰撞检测 + 穿透系统
///
/// 阶段一：AABB 粗筛 —— 子弹 vs 各装甲
/// 阶段二：本地坐标有向直线-线段精确求交 —— 收集所有命中
/// 阶段三：按命中时间 t 升序 → 穿甲逐层判定 → 模块销毁
class CollisionSystem
{
public:
    /// @brief 处理一帧内所有子弹对所有装甲的碰撞（含穿透逻辑）
    /// @param bullets  子弹列表（会被修改：销毁穿透耗尽的子弹）
    /// @param armors   装甲指针列表（会被修改：HP、模块状态）
    /// @return         所有命中信息，上层用于特效 / 事件 / 日志
    std::vector<HitInfo> ProcessFrame(
        std::vector<Bullet>&  bullets,
        std::vector<Armor*>&  armors);
};
