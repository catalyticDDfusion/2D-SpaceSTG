#include "ExhaustImpingement.h"
#include "../entity/ShipEntity.h"
#include "../entity/ShipEnemy.h"
#include "core/Constants.h"
#include <cmath>
#include <algorithm>
#include <cstdint>

// 尾流二次反比的半衰距离 = plumeLength/2；包围盒延长到 4×plumeLength，
// 使末端衰减到约 1.5%，避免在几何边界出现硬截断。
constexpr float kTailExtentScale = 4.f;

// ============================================================
// calcEnemySigma
// ============================================================
float ExhaustImpingement::calcEnemySigma(const ShipEntity& enemy,
                                          sf::Vector2f exhaustDir) {
    sf::FloatRect aabb = enemy.getBounds();
    sf::Vector2f c(aabb.position.x + aabb.size.x * 0.5f,
                   aabb.position.y + aabb.size.y * 0.5f);
    sf::Vector2f perp(-exhaustDir.y, exhaustDir.x);
    float corners[4][2] = {
        {aabb.position.x,                aabb.position.y},
        {aabb.position.x + aabb.size.x,  aabb.position.y},
        {aabb.position.x,                aabb.position.y + aabb.size.y},
        {aabb.position.x + aabb.size.x,  aabb.position.y + aabb.size.y},
    };
    float maxD = 0.f;
    for (int i = 0; i < 4; ++i) {
        float proj = std::abs((corners[i][0] - c.x) * perp.x +
                              (corners[i][1] - c.y) * perp.y);
        maxD = std::max(maxD, proj);
    }
    return std::max(maxD, 10.f);
}

float ExhaustImpingement::shadowConeTan(float sigma, float distance) {
    if (!(sigma > 0.f)) return 0.f;
    const float effDist = shadowSourceDistance(sigma, distance);
    if (!(effDist > 0.f)) return 0.f;
    // 阴影锥半角 θ = asin(σ / d_eff)，tanθ = σ / sqrt(d_eff² − σ²)。
    const float ratio = std::clamp(sigma / effDist, 0.f, 1.f);
    const float theta = std::asin(ratio);
    return std::tan(theta);
}

float ExhaustImpingement::shadowSourceDistance(float sigma, float distance) {
    if (!(sigma > 0.f)) return std::max(distance, 0.f);
    const float sinCap = std::sin(kMaxTailHalfAngleDeg * Const::PI / 180.f);
    // 角度超过上限时，把光源视为位于封顶角对应的切点距离处：
    // 这样锥边仍与舰体圆盘严格相切，而不是只截断斜率。
    return std::max(distance, sigma / sinCap);
}


void ExhaustImpingement::update(const ShipEntity& player,
                                 const std::list<ShipEnemy>& enemies,
                                 float jetPower, float thrustForce,
                                 float tanO, float tanH) {
    m_data.clear();

    if (thrustForce < 1.f) return;

    // ★ 喷口锚点必须与尾焰本体【同源】：走 ShipEntity::plumeNozzle()
    //   （= m_hardware.nozzleModuleId，装配期按 ModuleRole::Nozzle 解析）。
    sf::Vector2f nPos, backDir;
    if (!player.plumeNozzle(nPos, backDir)) return;

    float angleO   = std::atan(tanO);
    float angleH   = std::atan(tanH);
    float angleMid = (angleO + angleH) * 0.5f;
    float cosO     = std::cos(angleO);
    float cosMid   = std::cos(angleMid);

    for (const auto& enemy : enemies) {
        // 全体（含残骸）：与 exhaust 烧蚀伤害同规则。

        sf::Vector2f enemyCenter = enemy.getBounds().getCenter();
        sf::Vector2f toEnemy = enemyCenter - nPos;
        float dist2 = toEnemy.x * toEnemy.x + toEnemy.y * toEnemy.y;
        if (dist2 < 1.f) continue;
        float dist = std::sqrt(dist2);
        sf::Vector2f toDir = toEnemy / dist;

        float dotCone = toDir.x * backDir.x + toDir.y * backDir.y;
        if (dotCone < cosMid) continue;

        // 角度衰减: O=1, (H+O)/2=0
        float angleFactor = (dotCone >= cosO) ? 1.f
                            : (dotCone - cosMid) / (cosO - cosMid);
        if (angleFactor <= 0.f) continue;

        // 能流→亮度
        float energyFlux = jetPower / (12.56637f * dist2 + 0.1f);
        float opacity = std::min(kFluxToAlpha * std::sqrt(energyFlux), maxOpacity)
                        * angleFactor;

        // 动压→长度
        float plumeLen = baseLength
                       + kDynToLength * std::sqrt(thrustForce / (dist + 1.f));
        plumeLen = std::max(plumeLen * angleFactor, baseLength);

        // ★ 方向：敌舰→喷口（严格指向喷流源）
        sf::Vector2f toSource = nPos - enemyCenter;
        float srcLen2 = toSource.x * toSource.x + toSource.y * toSource.y;
        sf::Vector2f exhaustDir = (srcLen2 > 0.0001f)
            ? toSource / std::sqrt(srcLen2) : backDir;

        float sigma = calcEnemySigma(enemy, backDir);
        const float coneDist = shadowSourceDistance(sigma, dist);
        const float coneTan = shadowConeTan(sigma, dist);

        ImpingementData d;
        d.exhaustDir    = exhaustDir;   // 敌舰→喷口
        d.enemyCenter   = enemyCenter;
        d.sigma_enemy   = sigma;
        d.plumeLength   = plumeLen;
        d.tanHalfAngle  = coneTan;
        d.sourceDistance = coneDist;
        d.opacity       = opacity;
        d.color         = color;
        m_data.push_back(d);
    }
}


void ExhaustImpingement::clear() {
    m_data.clear();
}

ImpingementData ExhaustImpingement::makeRadiationAblation(const ShipEntity& target,
                                                          sf::Vector2f source,
                                                          float opacity, float plumeLength,
                                                          sf::Color color) {
    ImpingementData d;
    if (opacity <= 0.f) return d;
    const sf::Vector2f center = target.getBounds().getCenter();
    const sf::Vector2f toSource = source - center;
    const float len2 = toSource.x * toSource.x + toSource.y * toSource.y;
    if (len2 <= 0.0001f) return d;
    const sf::Vector2f dir = toSource / std::sqrt(len2);

    d.exhaustDir   = dir;    // 敌舰→光源：shader 照亮面向爆心的前半圆
    d.enemyCenter  = center;
    d.sigma_enemy  = calcEnemySigma(target, dir);
    d.plumeLength  = plumeLength;
    d.sourceDistance = shadowSourceDistance(d.sigma_enemy, std::sqrt(len2));
    d.tanHalfAngle = shadowConeTan(d.sigma_enemy, std::sqrt(len2));
    d.opacity      = opacity;
    d.color        = color;
    return d;
}

void ExhaustImpingement::addRadiationAblation(const ImpingementData& data) {
    if (data.opacity <= 0.f) return;
    ImpingementData d = data;
    d.opacity = std::min(d.opacity, maxOpacity);
    m_data.push_back(d);
}

void ExhaustImpingement::draw(sf::RenderTarget& target) {
    if (m_data.empty()) return;

    if (!m_shaderReady) {
        if (!m_shader.loadFromFile("assets/exhaust_impinge.frag",
                                     sf::Shader::Type::Fragment))
            printf("[WARN] exhaust_impinge.frag load failed\n");
        m_shaderReady = true;
    }

    for (const auto& d : m_data) {
        // exhaustDir = 敌舰→喷口。shader 里 z>0 = 朝向喷口（前半圆）， z<0 = 尾锥
        sf::Vector2f dir  = d.exhaustDir;
        sf::Vector2f perp(-dir.y, dir.x);

        float fwdExt = d.sigma_enemy;    // 朝向喷口（+dir）
        // 尾流从各射线的出射点起算，中央射线在圆盘背缘才出射（轴向已占 σ）；
        // 包围盒要留出这段距离，否则大锥角时尾缘会在仍有亮度的位置被矩形截断。
        float bwdExt = d.sigma_enemy + d.plumeLength * kTailExtentScale;   // 背离喷口（-dir）
        // 切线锥在尾流末端更宽：覆盖 (D + bwd)·tanθ。
        float latExt = std::max(d.sigma_enemy,
                                (d.sourceDistance + bwdExt) * d.tanHalfAngle);

        float pad = 10.f;
        sf::VertexArray va(sf::PrimitiveType::TriangleStrip, 4);
        sf::Vector2f c00 = d.enemyCenter + dir * (fwdExt + pad) - perp * (latExt + pad);
        sf::Vector2f c10 = d.enemyCenter - dir * (bwdExt + pad) - perp * (latExt + pad);
        sf::Vector2f c01 = d.enemyCenter + dir * (fwdExt + pad) + perp * (latExt + pad);
        sf::Vector2f c11 = d.enemyCenter - dir * (bwdExt + pad) + perp * (latExt + pad);
        va[0].position  = c00; va[0].texCoords = c00; va[0].color = sf::Color::White;
        va[1].position  = c10; va[1].texCoords = c10; va[1].color = sf::Color::White;
        va[2].position  = c01; va[2].texCoords = c01; va[2].color = sf::Color::White;
        va[3].position  = c11; va[3].texCoords = c11; va[3].color = sf::Color::White;

        m_shader.setUniform("enemyCenter",  d.enemyCenter);
        m_shader.setUniform("exhaustDir",   d.exhaustDir);
        m_shader.setUniform("sigma_enemy",  d.sigma_enemy);
        m_shader.setUniform("plumeLength",  d.plumeLength);
        m_shader.setUniform("sourceDist",   d.sourceDistance);
        m_shader.setUniform("opacity",      d.opacity);
        m_shader.setUniform("color",
            sf::Glsl::Vec4{d.color.r / 255.f, d.color.g / 255.f,
                           d.color.b / 255.f, d.color.a / 255.f});

        sf::RenderStates st;
        st.shader    = &m_shader;
        st.blendMode = sf::BlendAdd;
        target.draw(va, st);
    }
}
