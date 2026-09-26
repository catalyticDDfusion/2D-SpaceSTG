#include "Nagv.h"
#include "../core/Constants.h"   // Const::PI
#include <cmath>
#include <algorithm>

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

    // 除以距离得到角速度
    sf::Vector2f angularVelocity = v_perp / std::max(dist, 0.1f);
    // 返回
    return angularVelocity;
}
// 导弹ai
sf::Vector2f missileAi(sf::Vector2f fromP, sf::Vector2f fromV, sf::Vector2f toP, sf::Vector2f toV, float nagvProp) {
    sf::Vector2f pp = chaseUnitVector(fromP, toP);
    sf::Vector2f pn = propUnitVector(fromP, fromV, toP, toV);

    // 限制比例系数在 0 到 inf 之间
    nagvProp = std::max(0.f, nagvProp);

    // 线性插值混合 PP 和 PN
    sf::Vector2f mixed = pp + pn * nagvProp;

    // 归一化返回
    float length = std::sqrt(mixed.x * mixed.x + mixed.y * mixed.y);
    if (length > 0.0001f) {
        return mixed / length;
    }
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

// ============================================================
// 新导航原语
// ============================================================

// 角度归一化到 (-180, 180]
float wrapPiDeg(float deg) {
    while (deg >  180.f) deg -= 360.f;
    while (deg < -180.f) deg += 360.f;
    return deg;
}

// 期望加速度：速度指令 + PD + 制动距离限速。
// ① 位置误差 → 期望相对速度（比例）；② 用制动距离上限 vCap=√(2·aMax·|e_p|) 限速
//   —— 保证任何距离都刹得住（否则饱和下会冲过头/绕圈/甩飞，且狂烧燃料）；
// ③ 速度误差 → 期望加速度，按 aMax 限幅。
// 无 vCap 时线性临界阻尼（Kd=2√Kp）无超调；但执行器饱和会破坏该假设，故必须限速。
sf::Vector2f guidanceAccel(sf::Vector2f p, sf::Vector2f v, const Station& g,
                           float aMax, const NavTuning& tune) {
    sf::Vector2f e_p = g.pos - p;
    float d = std::sqrt(e_p.x * e_p.x + e_p.y * e_p.y);

    // 位置 → 期望【相对】速度
    sf::Vector2f vRel = tune.Kp * e_p;

    // 制动距离限速（相对速度上限）
    float aEff = (aMax > 1e-3f) ? aMax : 1e-3f;
    float vCap = std::sqrt(2.f * aEff * d);
    if (tune.vMax > 0.f && tune.vMax < vCap) vCap = tune.vMax;
    float vr = std::sqrt(vRel.x * vRel.x + vRel.y * vRel.y);
    if (vr > vCap && vr > 1e-6f) vRel *= (vCap / vr);

    // 速度指令 → 期望加速度（对站速度做前导）
    sf::Vector2f v_des = g.vel + vRel;
    sf::Vector2f a = g.accel + tune.Kd * (v_des - v);

    if (aMax > 0.f) {
        float len = std::sqrt(a.x * a.x + a.y * a.y);
        if (len > aMax) a *= (aMax / len);
    }
    return a;
}

// 姿态仲裁：小机动 → 船头对敌、喷管吃掉偏转；大机动 → 船头只让"必要的最少角度"。
AttitudeOutput arbitrateAttitude(sf::Vector2f aimDir, sf::Vector2f aDes,
                                 float gimbalLimitDeg, const NavTuning& tune) {
    AttitudeOutput out;

    // aimDir 归一化（零向量兜底 +x）
    float aimLen = std::sqrt(aimDir.x * aimDir.x + aimDir.y * aimDir.y);
    sf::Vector2f aim = (aimLen > 1e-6f) ? sf::Vector2f(aimDir / aimLen)
                                        : sf::Vector2f(1.f, 0.f);
    out.noseDir = aim;
    out.gimbal  = 0.f;

    // 不推进 → 纯对敌
    float aLen = std::sqrt(aDes.x * aDes.x + aDes.y * aDes.y);
    if (aLen < tune.aDead) return out;

    sf::Vector2f thrust = aDes / aLen;
    const float PI = Const::PI;
    float aimDeg  = std::atan2(aim.y, aim.x) * 180.f / PI;
    float thrDeg  = std::atan2(thrust.y, thrust.x) * 180.f / PI;
    float delta   = wrapPiDeg(thrDeg - aimDeg);
    float gLimit  = std::max(0.f, gimbalLimitDeg);

    if (std::abs(delta) <= gLimit) {
        // 需求在偏转窗口内 → 船头完全对敌
        out.noseDir = aim;
        out.gimbal  = (gLimit > 1e-6f) ? (delta / gLimit) : 0.f;
    } else {
        // 超出窗口 → 船头让到"刚好够用"，其余仍对敌
        // ★ gLimit=0（无矢量）时退化为"船头=推力方向"，且不产生任何偏转指令。
        if (gLimit > 1e-6f) {
            float g = (delta > 0.f) ? gLimit : -gLimit;
            out.gimbal = (delta > 0.f) ? 1.f : -1.f;
            float noseDeg = thrDeg - g;
            float rad = noseDeg * PI / 180.f;
            out.noseDir = sf::Vector2f(std::cos(rad), std::sin(rad));
        } else {
            out.noseDir = thrust;
            out.gimbal  = 0.f;
        }
    }
    return out;
}
