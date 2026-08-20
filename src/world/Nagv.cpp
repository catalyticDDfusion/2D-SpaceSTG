#include "Nagv.h"
#include <cmath>
//PP
sf::Vector2f chaseUnitVector(sf::Vector2f fromP, sf::Vector2f toP) {
    sf::Vector2f dir = toP - fromP;
    float length = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (length != 0.f) return dir / length;
    return sf::Vector2f(0.f, 0.f);
}
// 朝世界坐标点飞行（无目标实体，持续加速）
sf::Vector2f mouseChase(sf::Vector2f fromP, sf::Vector2f toP) {
    sf::Vector2f dir = toP - fromP;
    float length = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (length != 0.f) return dir / length;
    return sf::Vector2f(0.f, 0.f);
}
//VP
sf::Vector2f coSpeedUnitVector(sf::Vector2f fromV, sf::Vector2f toV) {
    sf::Vector2f dir = toV - fromV;
    float length = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (length != 0.f) return dir / length;
    return sf::Vector2f(0.f, 0.f);
}
//PN
sf::Vector2f propUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV) {
    sf::Vector2f dir = toP - fromP;
    float dist = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (dist == 0.f) return sf::Vector2f(0.f, 0.f);

    // 视线方向的单位向量
    sf::Vector2f u = dir / dist;
    
    // 相对速度
    sf::Vector2f v_rel = toV - fromV;
    
    // 相对速度在视线方向上的投影
    float v_rel_dot_u = v_rel.x * u.x + v_rel.y * u.y;
    
    // 相对速度在垂直于视线方向上的分量
    sf::Vector2f v_perp = v_rel - v_rel_dot_u * u;
    
    // 获取垂直方向上的单位向量
    float v_perp_len = std::sqrt(v_perp.x * v_perp.x + v_perp.y * v_perp.y);
    if (v_perp_len > 0.0001f) {
        return v_perp / v_perp_len;
    }
    
    return sf::Vector2f(0.f, 0.f);
}
//PN变体，消除平行于连线的相对速度
sf::Vector2f perpPropUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV) {
    sf::Vector2f dir = toP - fromP;
    float dist = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (dist == 0.f) return sf::Vector2f(0.f, 0.f);

    // 视线方向的单位向量
    sf::Vector2f u = dir / dist;
    
    // 相对速度
    sf::Vector2f v_rel = toV - fromV;
    
    // 相对速度在视线方向上的投影
    float v_rel_dot_u = v_rel.x * u.x + v_rel.y * u.y;
    
    // 消除平行于连线的相对速度分量
    sf::Vector2f v_perp = v_rel - v_rel_dot_u * u;
    
    // 获取垂直方向上的单位向量
    float v_perp_len = std::sqrt(v_perp.x * v_perp.x + v_perp.y * v_perp.y);
    if (v_perp_len > 0.0001f) {
        return v_perp / v_perp_len;
    }
    
    return sf::Vector2f(0.f, 0.f);
}
// 导弹ai
sf::Vector2f missileAi(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float nagvProp) {
    sf::Vector2f pp = chaseUnitVector(fromP, toP);
    sf::Vector2f pn = propUnitVector(fromP, fromV, toP, toV);

    // 限制比例系数在 0 到 1 之间
    if (nagvProp < 0.f) nagvProp = 0.f;
    if (nagvProp > 1.f) nagvProp = 1.f;

    // 线性插值混合 PP 和 PN
    sf::Vector2f mixed = pp * (1.f - nagvProp) + pn * nagvProp;

    // 归一化返回
    float length = std::sqrt(mixed.x * mixed.x + mixed.y * mixed.y);
    if (length > 0.0001f) {
        return mixed / length;
    }

    return sf::Vector2f(0.f, 0.f);
}

// 敌舰船ai
NagvOutput enemyAI(sf::Vector2f playerP, sf::Vector2f playerV, sf::Vector2f enemyP, sf::Vector2f enemyV, const EnemyNavParams& params) {
    sf::Vector2f toPlayer = playerP - enemyP;
    float distance = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y);

    if (distance <= 0.0001f) return {sf::Vector2f(0.f, 0.f), 0.f, 0.f};
    sf::Vector2f dirToPlayer = toPlayer / distance;

    // 1. 径向场：指向主角的场
    float radialMag = params.radialFactor * (distance - params.optimalDistance);
    sf::Vector2f radialForce = dirToPlayer * radialMag;

    // 2. 旋场：垂直于连线方向
    // 基础正交向量 (-y, x)，乘以方向开关参数
    sf::Vector2f tangentialDir(-dirToPlayer.y, dirToPlayer.x);
    sf::Vector2f tangentialForce = tangentialDir * (params.tangentialFactor * params.orbitDirection);
    sf::Vector2f mix = radialForce + tangentialForce;

    // 线性阻尼
    sf::Vector2f v_rel = enemyV - playerV;
    sf::Vector2f dragForce = -params.linearDamping * v_rel * 60.0f;

    // ── 误差（供上层 urgency 计算）──
    float posError = std::abs(distance - params.optimalDistance);
    float velError = std::sqrt(v_rel.x * v_rel.x + v_rel.y * v_rel.y);

    // 计算意图推进方向
    sf::Vector2f desiredThrust = 8.0f * mix + dragForce;
    float thrustMag = std::sqrt(desiredThrust.x * desiredThrust.x + desiredThrust.y * desiredThrust.y);
    if (thrustMag > 3.f) {
        return {desiredThrust / thrustMag, posError, velError};
    }
    return {sf::Vector2f(0.f, 0.f), posError, velError};
}

// 自机狙
sf::Vector2f propUnitVector(sf::Vector2f fromP, sf::Vector2f toP) {
    sf::Vector2f dir = toP - fromP;
    float length = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (length != 0.f) return dir / length;
    return sf::Vector2f(0.f, 0.f);
}

// 预瞄狙击
sf::Vector2f perpPropUnitVector(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float projV) {
    sf::Vector2f hitDx = predictiveInterceptVector(fromP, fromV, toP, toV, projV);
    float len = std::sqrt(hitDx.x * hitDx.x + hitDx.y * hitDx.y);
    if (len > 0.f) {
        return hitDx / len;
    }
    return sf::Vector2f(0.f, 0.f);
}

// 真实预测命中点 (世界坐标): 返回 fromP → 拦截点 的向量, 供炮塔瞄准真实目标。
// 无正解（弹速不够/追不上）→ 返回 (0,0)。
sf::Vector2f predictiveInterceptVector(sf::Vector2f fromP, sf::Vector2f fromV,
                                       sf::Vector2f toP, sf::Vector2f toV, float projV) {
    sf::Vector2f dx = toP - fromP;
    sf::Vector2f v0 = toV - fromV;

    float a = (v0.x * v0.x + v0.y * v0.y) - (projV * projV);
    float b = 2.f * (dx.x * v0.x + dx.y * v0.y);
    float c = dx.x * dx.x + dx.y * dx.y;

    float t = -1.f;

    if (std::abs(a) < 1e-6f) {
        if (std::abs(b) > 1e-6f) {
            t = -c / b;
        }
    } else {
        float delta = b * b - 4.f * a * c;
        if (delta >= 0.f) {
            float sqrt_delta = std::sqrt(delta);
            float t1 = (-b - sqrt_delta) / (2.f * a);
            float t2 = (-b + sqrt_delta) / (2.f * a);

            if (t1 > 0.f && t2 > 0.f) {
                t = std::min(t1, t2);
            } else if (t1 > 0.f) {
                t = t1;
            } else if (t2 > 0.f) {
                t = t2;
            }
        }
    }

    // 如果无正解（即子弹速度不够或追不上），退回(0,0)
    if (t <= 0.f) {
        return sf::Vector2f(0.f, 0.f);
    }

    // 根据预期相遇时间 t 计算修正后的瞄准向量 (真实拦截偏移)
    return dx + v0 * t;
}

// 真实预测命中点 (世界坐标)。失败 → (0,0)。
sf::Vector2f predictiveInterceptPoint(sf::Vector2f fromP, sf::Vector2f fromV,
                                      sf::Vector2f toP, sf::Vector2f toV, float projV) {
    sf::Vector2f hitDx = predictiveInterceptVector(fromP, fromV, toP, toV, projV);
    if (hitDx.x == 0.f && hitDx.y == 0.f) return sf::Vector2f(0.f, 0.f);
    return fromP + hitDx;
}