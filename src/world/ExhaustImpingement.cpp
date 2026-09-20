#include "ExhaustImpingement.h"
#include "../entity/ShipEntity.h"
#include "../entity/ShipEnemy.h"
#include <cmath>
#include <algorithm>
#include <cstdint>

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

// ============================================================
// update
// ============================================================

void ExhaustImpingement::update(const ShipEntity& player,
                                 const std::list<ShipEnemy>& enemies,
                                 float jetPower, float thrustForce,
                                 float tanO, float tanH) {
    // ★ 本函数自己清缓冲，不依赖渲染侧 clear()：「跑了 update 没跑 render」的帧
    //   否则会让 m_data 无界增长，遮挡列表也会拿到重复项。
    m_data.clear();

    if (thrustForce < 1.f) return;

    // ★ 喷口锚点必须与尾焰本体【同源】：走 ShipEntity::plumeNozzle()
    //   （= m_hardware.nozzleModuleId，装配期按 ModuleRole::Nozzle 解析）。
    //   ★ 不要改成“按名字找模块”：模块定义里 name == id（如 nozzle_pPR），
    //     没有任何一个叫 "Nozzle"，按名字恒找不到。
    sf::Vector2f nPos, backDir;
    if (!player.plumeNozzle(nPos, backDir)) return;

    float angleO   = std::atan(tanO);
    float angleH   = std::atan(tanH);
    float angleMid = (angleO + angleH) * 0.5f;
    float cosO     = std::cos(angleO);
    float cosMid   = std::cos(angleMid);

    for (const auto& enemy : enemies) {
        // 全体（含残骸）：与 exhaust 烧蚀伤害同规则。残骸装甲位姿由 ShipEnemy
        // 构造末 syncVisuals() 保证, getBounds()/calcEnemySigma 坐标有效。

        sf::Vector2f enemyCenter = enemy.getBounds().getCenter();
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

// 渲染侧在 draw 之后调用；update() 开头也会清一次（双保险，防漏帧累积）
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
