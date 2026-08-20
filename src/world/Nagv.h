#pragma once
#include <SFML/Graphics.hpp>

// ============================================================
// 导航参数 & 输出结构
// ============================================================

struct EnemyNavParams {
    float optimalDistance;      // 推荐距离
    float radialFactor;         // 径向强度系数 (即 k)
    float tangentialFactor;     // 旋场强度系数
    float orbitDirection;       // 旋场方向，1.0f 或 -1.0f
    float linearDamping;        // 线性阻尼系数 (对应阻力项)

    // ★ 跨帧节流状态（每舰持久）：多敌舰共用 EnemyCmd 时防止状态串扰
    sf::Vector2f lastThrustDir{1.f, 0.f};   // 推力方向维持
    float        currentThrottle = 0.05f;   // 当前节流（限幅用）
};

struct NagvOutput {
    sf::Vector2f direction;       // 归一化机动方向，零 = 方向维持
    float positionError = 0.f;    // |r - r_opt| (m)，用于 urgency
    float velocityError = 0.f;    // |v_rel| (m/s)，用于 urgency
};

// ============================================================
// 函数声明
// ============================================================

//PP纯追逐
sf::Vector2f chaseUnitVector(sf::Vector2f fromP, sf::Vector2f toP);
// 朝世界坐标点追逐（无目标实体，持续加速）
sf::Vector2f mouseChase(sf::Vector2f fromP, sf::Vector2f toP);
//VP纯速度匹配
sf::Vector2f coSpeedUnitVector(sf::Vector2f fromV, sf::Vector2f toV);
//PN纯比例导航
sf::Vector2f propUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV);
//PN的一个变体，消除平行于连线的相对速度
sf::Vector2f perpPropUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV);

// 导弹ai
sf::Vector2f missileAi(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float nagvProp);

//敌舰船ai
NagvOutput enemyAI(sf::Vector2f playerP, sf::Vector2f playerV, sf::Vector2f enemyP, sf::Vector2f enemyV, const EnemyNavParams& params);

//自机狙
sf::Vector2f propUnitVector(sf::Vector2f fromP, sf::Vector2f toP);
//预瞄狙击
sf::Vector2f perpPropUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float projV);
// 真实预测拦截向量 (fromP → 拦截点); 无正解 → (0,0)
sf::Vector2f predictiveInterceptVector(sf::Vector2f fromP, sf::Vector2f fromV,
                                       sf::Vector2f toP, sf::Vector2f toV, float projV);
// 真实预测命中点 (世界坐标); 无正解 → (0,0)
sf::Vector2f predictiveInterceptPoint(sf::Vector2f fromP, sf::Vector2f fromV,
                                      sf::Vector2f toP, sf::Vector2f toV, float projV);
