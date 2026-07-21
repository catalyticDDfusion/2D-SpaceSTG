#pragma once
#include <SFML/System/Vector2.hpp>
#include <cmath>

/// @brief 直线-线段求交结果
struct HitResult
{
    bool        hit = false;       // 是否命中
    sf::Vector2f localPoint;       // 交点（本地坐标）
    float       time = 0.0f;       // 命中时刻 t（秒），t=0=当前帧，t<0=过去
};

/// @brief 有向直线与线段的精确求交（Cramer 法则，天然处理垂直线段）
///
/// 直线:  P(t) = lineOrigin + t * lineVelocity,  t ∈ (-∞, +∞)
/// 线段:  S(u) = segA      + u * segDir,          u ∈ [0, 1]
///
/// 子弹轨迹以速度矢量直接参数化，t 即为命中时间（秒）：
///   t=0  → 当前帧位置
///   t<0  → 过去位置（离散穿透场景：碰撞发生在若干秒前）
///   t>0  → 未来位置
///
/// 关键设计：t 不做裁剪。
/// 离散模拟中高速子弹可能在一帧内穿过 AABB 进入舰船内部，
/// 此时真正的弹着点对应 t < 0（在当前帧之前已发生碰撞）。
/// 上层取最小 t 确定"第一个交点"，同时获得精确命中时刻。
///
/// 求解:  t * lineVel - u * segDir = segA - lineOrigin
/// 使用 2x2 Cramer 法则：
///   det = cross(segDir, lineVel)
///   t   = cross(segDir, diff)    / det
///   u   = cross(lineVel, diff)   / det
///
/// 由于全程使用参数化形式，垂直/水平线段无需特殊分支。
///
/// @param lineOrigin   直线在 t=0 的位置（本地坐标，通常是子弹当前帧位置）
/// @param lineVelocity 速度矢量（本地坐标，方向×速率）
/// @param segA         线段端点 A
/// @param segB         线段端点 B
/// @return             命中结果（t 可为任意实数）
inline HitResult LineSegmentIntersect(
    sf::Vector2f lineOrigin,
    sf::Vector2f lineVelocity,
    sf::Vector2f segA,
    sf::Vector2f segB)
{
    HitResult result;

    sf::Vector2f segDir = segB - segA;
    sf::Vector2f diff   = segA - lineOrigin;

    // cross(segDir, lineVel) = segDir.x * lineVel.y - segDir.y * lineVel.x
    float det = segDir.x * lineVelocity.y - segDir.y * lineVelocity.x;

    constexpr float EPSILON = 1e-6f;
    if (std::abs(det) < EPSILON)
    {
        // 平行或重合，无交点（或无穷多交点，忽略）
        return result;
    }

    // Cramer 法则
    float t = (segDir.x * diff.y - segDir.y * diff.x) / det;         // 命中时间（可为任意实数）
    float u = (lineVelocity.x * diff.y - lineVelocity.y * diff.x) / det; // 线段参数

    // 仅要求交点落在线段上 (u ∈ [0,1])，t 不做裁剪
    // 上层通过取最小 t 来确定沿运动方向的"第一个交点"
    if (u >= 0.0f && u <= 1.0f)
    {
        result.hit        = true;
        result.localPoint = segA + u * segDir;
        result.time       = t;
    }

    return result;
}
