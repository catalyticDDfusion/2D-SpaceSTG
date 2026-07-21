#include "ExhaustImpingement.h"
#include "../entity/ShipPlayer.h"
#include "../entity/ShipEnemy.h"
#include "../system/propulsion/JetExhaust.h"
#include <cmath>
#include <algorithm>
#include <cstdint>

// ============================================================
// calcDivergence — 抄 JetExhaust::draw() Step 3
// ============================================================
void ExhaustImpingement::calcDivergence(const ExhaustState& es,
                                         float& tanO, float& tanH) {
    static constexpr double kB   = 1.380649e-23;
    static constexpr double mH   = 1.6735575e-27;
    static constexpr double mO   = 2.6560180e-26;
    static constexpr float  ThetaF = 0.035f;

    float ve = std::max(es.ve, 1.f);
    float Tm = std::max(es.T_mix_K, 1.f);
    float f  = es.frozenness;

    float vthH = std::sqrt(2.f * static_cast<float>(kB) * Tm / static_cast<float>(mH));
    float vthO = std::sqrt(2.f * static_cast<float>(kB) * Tm / static_cast<float>(mO));
    float tcH  = std::max(vthH / ve, ThetaF);
    float tcO  = std::max(vthO / ve, ThetaF);

    tanO = ThetaF + (tcO - ThetaF) * (1.f - f);
    tanH = ThetaF + (tcH - ThetaF) * (1.f - f);
}

// ============================================================
// calcEnemySigma
// ============================================================
float ExhaustImpingement::calcEnemySigma(const ShipEnemy& enemy,
                                          sf::Vector2f exhaustDir) {
    sf::FloatRect aabb = enemy.getHullAABB();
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

// ============================================================
// update
// ============================================================

void ExhaustImpingement::update(const ShipPlayer& player,
                                 const std::list<ShipEnemy>& enemies,
                                 float jetPower, float thrustForce,
                                 const ExhaustState& es) {
    if (thrustForce < 1.f) return;

    float rad = player.angle * 3.14159265f / 180.f;
    sf::Vector2f backDir(-std::cos(rad), -std::sin(rad));

    int nid = player.armor.FindModule("Nozzle");
    if (nid < 0) return;
    sf::Vector2f nPos = player.armor.GetModuleWorldCenter(nid);

    float tanO, tanH;
    calcDivergence(es, tanO, tanH);
    float angleO   = std::atan(tanO);
    float angleH   = std::atan(tanH);
    float angleMid = (angleO + angleH) * 0.5f;
    float cosO     = std::cos(angleO);
    float cosMid   = std::cos(angleMid);

    for (const auto& enemy : enemies) {
        if (enemy.isDead()) continue;

        sf::Vector2f enemyCenter = enemy.getHullAABB().getCenter();
        sf::Vector2f toEnemy = enemyCenter - nPos;
        float dist2 = toEnemy.x * toEnemy.x + toEnemy.y * toEnemy.y;
        if (dist2 < 1.f) continue;
        float dist = std::sqrt(dist2);
        sf::Vector2f toDir = toEnemy / dist;

        // 锥内检测（用全局 backDir）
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

        ImpingementData d;
        d.exhaustDir    = exhaustDir;   // 敌舰→喷口
        d.enemyCenter   = enemyCenter;
        d.sigma_enemy   = sigma;
        d.plumeLength   = plumeLen;
        d.tanHalfAngle  = tanO;
        d.opacity       = opacity;
        d.color         = color;
        m_data.push_back(d);
    }
}

// ============================================================
// clear / draw
// ============================================================

void ExhaustImpingement::clear() {
    m_data.clear();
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
        // exhaustDir = 敌舰→喷口。shader 里 z>0 = 朝向喷口（前半圆）, z<0 = 尾锥
        sf::Vector2f dir  = d.exhaustDir;
        sf::Vector2f perp(-dir.y, dir.x);

        float fwdExt = d.sigma_enemy;    // 朝向喷口（+dir）
        float bwdExt = d.plumeLength;    // 背离喷口（-dir）
        float latExt = d.sigma_enemy + d.plumeLength * d.tanHalfAngle;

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
        m_shader.setUniform("tanHalfAngle", d.tanHalfAngle);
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
