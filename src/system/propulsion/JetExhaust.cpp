#include "JetExhaust.h"
#include "../../world/Bloom.h"
#include <cmath>
#include <algorithm>
#include <cstdint>

// ============================================================
// 物理常数
// ============================================================
static constexpr double k_B    = 1.380649e-23;   // 玻尔兹曼常数 (J/K)
static constexpr double m_H_kg = 1.6735575e-27;  // 氢原子质量 (kg)
static constexpr double m_D_kg = 3.3435838e-27;  // 氘原子质量 (kg)
static constexpr double m_O_kg = 2.6560180e-26;  // 氧-16 原子质量 (kg)
// ============================================================
// setState
// ============================================================
void JetExhaust::setState(const ExhaustState& s) {
    m_state = s;
}

// ============================================================
// computeProjectedWidth
// ============================================================
float JetExhaust::computeProjectedWidth(const EnemySplashInfo& enemy,
                                        sf::Vector2f exhaustDir) {
    float rad = enemy.facingAngleDeg * 3.14159265f / 180.f;
    sf::Vector2f fwd(std::cos(rad), std::sin(rad));
    sf::Vector2f right(-std::sin(rad), std::cos(rad));
    sf::Vector2f perp(-exhaustDir.y, exhaustDir.x);

    float w = enemy.aabb.size.x;
    float h = enemy.aabb.size.y;
    return w * std::abs(right.x * perp.x + right.y * perp.y)
         + h * std::abs(fwd.x   * perp.x + fwd.y   * perp.y);
}

// ============================================================
// computeSplashTrapezoid — 等腰梯形, 腰指向喷流源
// ============================================================
std::array<sf::Vector2f, 4> JetExhaust::computeSplashTrapezoid(
    sf::Vector2f nozzlePos, sf::Vector2f exhaustDir,
    sf::Vector2f enemyCenter, float projWidth, float height) {
    float hw = projWidth * 0.5f;
    sf::Vector2f perp(-exhaustDir.y, exhaustDir.x);

    sf::Vector2f L_near = enemyCenter + perp * hw;
    sf::Vector2f R_near = enemyCenter - perp * hw;

    sf::Vector2f L_dir = L_near - nozzlePos;
    float L_len = std::hypot(L_dir.x, L_dir.y);
    sf::Vector2f L_far = (L_len > 0.001f) ? L_near + (L_dir / L_len) * height
                                          : L_near + exhaustDir * height;

    sf::Vector2f R_dir = R_near - nozzlePos;
    float R_len = std::hypot(R_dir.x, R_dir.y);
    sf::Vector2f R_far = (R_len > 0.001f) ? R_near + (R_dir / R_len) * height
                                          : R_near + exhaustDir * height;

    return {L_far, L_near, R_near, R_far};
}

// ============================================================
// drawLayer — 梯形喷流 (从喷口半径 R_exit 开始, 半角发散)
// ============================================================
void JetExhaust::drawLayer(sf::RenderTarget& target, float exitRadius,
                           float length, float halfAngle,
                           sf::Color core, sf::Color tip,
                           float alphaScale) const {
    if (!m_state.active || length <= 0.f || alphaScale <= 0.f) return;

    float halfRad  = halfAngle * 3.14159265f / 180.f;
    float nearHalf = exitRadius;
    float farHalf  = exitRadius + length * std::tan(halfRad);

    sf::Vector2f dir  = m_state.direction;
    sf::Vector2f perp(-dir.y, dir.x);

    sf::VertexArray strip(sf::PrimitiveType::TriangleStrip, 4);

    sf::Color src = core;
    src.a = static_cast<uint8_t>(std::clamp(core.a * alphaScale, 0.f, 255.f));

    strip[0].position = m_state.nozzlePos - perp * nearHalf;
    strip[0].color    = src;
    strip[1].position = m_state.nozzlePos + perp * nearHalf;
    strip[1].color    = src;

    strip[2].position = m_state.nozzlePos + dir * length - perp * farHalf;
    strip[2].color    = tip;
    strip[3].position = m_state.nozzlePos + dir * length + perp * farHalf;
    strip[3].color    = tip;

    sf::RenderStates states;
    states.blendMode = sf::BlendAdd;
    target.draw(strip, states);
}

// ============================================================
// drawPurpleGlow
// ============================================================
void JetExhaust::drawPurpleGlow(sf::RenderTarget& target, float exitRadius,
                                float length, float halfAngle, float alpha) const {
    if (alpha <= 0.f) return;
    drawLayer(target, exitRadius, length, halfAngle, purpleCore, purpleTip, alpha);
}

// ============================================================
// calcLength — 可见长度
// L = (R_e / k_tan) × ((I₀/I_min)^(1/p) − 1)
// ============================================================
float JetExhaust::calcLength(float I0, float p, float k_tan, float R_e, float I_min) {
    if (I0 <= I_min || k_tan <= 0.f) return 0.f;
    return (R_e / k_tan) * (std::pow(I0 / I_min, 1.f / p) - 1.f);
}

// ============================================================
// draw — 物理尾焰 (新模型)
// ============================================================
void JetExhaust::draw(sf::RenderTarget& target) {
    if (!m_state.active) return;

    // ---- 提取输入 (带最小值保护) ----
    float R_e   = std::max(m_state.R_exit, 0.01f);
    float v_ex  = std::max(m_state.ve, 1.f);
    float m_D   = std::max(m_state.plasmaFlow, 0.f);
    float m_W   = std::max(m_state.waterFlow, 0.f);
    float f     = m_state.frozenness;
    float T_mix = std::max(m_state.T_mix_K, 1.f);

    // ==========================================================
    // Step 1: 相对摩尔流量 (质量数归一化, 防溢出)
    // ==========================================================
    float Flow_D   = m_D / 2.0f;              // D 原子量=2
    float Flow_W_H = (m_W / 18.0f) * 2.0f;    // H₂O→2H
    float Flow_W_O = m_W / 18.0f;             // H₂O→1O

    // ==========================================================
    // Step 2: 相对密度 + 电子密度
    // ==========================================================
    float Base_Area = R_e * R_e * v_ex;       // 体积流率基准 (m³/s)
    float n_H_raw = (Flow_D + Flow_W_H) / Base_Area;
    float n_O_raw = Flow_W_O / Base_Area;
    // 密度归一化: 质量数摩尔流率 → 量级桥接到 I₀ 公式
    float n_H = n_H_raw * densityNorm;
    float n_O = n_O_raw * densityNorm;
    float n_e = n_H + Z_O * n_O;

    // ==========================================================
    // Step 3: 发散角 (热速度 + frozenness 桥接)
    // ==========================================================
    float v_th_H  = static_cast<float>(std::sqrt(2.0 * k_B * static_cast<double>(T_mix) / m_H_kg));
    float v_th_O  = static_cast<float>(std::sqrt(2.0 * k_B * static_cast<double>(T_mix) / m_O_kg));
    float v_th_D  = static_cast<float>(std::sqrt(2.0 * k_B * static_cast<double>(T_mix) / m_D_kg));

    float tan_cont_H  = v_th_H / v_ex;
    float tan_cont_O  = v_th_O / v_ex;
    float tan_cont_Br = v_th_D / v_ex;

    // 连续流角不得小于几何最小值
    tan_cont_H  = std::max(tan_cont_H,  Theta_Frozen);
    tan_cont_O  = std::max(tan_cont_O,  Theta_Frozen);
    tan_cont_Br = std::max(tan_cont_Br, Theta_Frozen);

    // frozenness 桥接: f=0→连续(宽), f=1→冻结(窄)
    m_k_tan_H  = Theta_Frozen + (tan_cont_H  - Theta_Frozen) * (1.f - f);
    m_k_tan_O  = Theta_Frozen + (tan_cont_O  - Theta_Frozen) * (1.f - f);
    m_k_tan_Br = Theta_Frozen + (tan_cont_Br - Theta_Frozen) * (1.f - f);

    // ==========================================================
    // Step 4: 喷口亮度 I₀
    // ==========================================================
    float z2 = Z_O * Z_O;
    m_I0_H  = C_H  * n_e * n_H * R_e;
    m_I0_O  = C_O  * n_e * n_O * z2 * R_e;
    m_I0_Br = C_Br * n_e * (n_H + z2 * n_O) * R_e;

    // ==========================================================
    // Step 5: 可见长度
    // ==========================================================
    m_L_H  = std::clamp(calcLength(m_I0_H,  p_H,  m_k_tan_H,  R_e, I_min), L_min, L_max);
    m_L_O  = std::clamp(calcLength(m_I0_O,  p_O,  m_k_tan_O,  R_e, I_min), L_min, L_max);
    m_L_Br = std::clamp(calcLength(m_I0_Br, p_Br, m_k_tan_Br, R_e, I_min), L_min, L_max);

    // ==========================================================
    // Step 6: I₀ → alpha 映射
    // ==========================================================
    m_alpha_H  = std::clamp(kAlpha * std::log10(1.f + m_I0_H),  0.f, 1.f);
    m_alpha_O  = std::clamp(kAlpha * std::log10(1.f + m_I0_O),  0.f, 1.f);
    m_alpha_Br = std::clamp(kAlpha * std::log10(1.f + m_I0_Br), 0.f, 1.f);

    // ==========================================================
    // Step 7: 紫色辉光 alpha
    // ==========================================================
    float totalA = m_alpha_Br + m_alpha_H + m_alpha_O;
    float purpleAlpha = 0.f;
    if (totalA < purpleDarkThresh && v_ex > 1000.f) {
        purpleAlpha = purpleAlphaMax;
    }

    // ==========================================================
    // Step 8: 连续函数着色器 — 世界空间 quad 直接求值
    //         三层各自k_tan, 二次反比轴向衰减, 无 RT 无离散采样
    // ==========================================================
    if (!m_plumeInited) {
        if (!m_plumeShader.loadFromFile("assets/exhaust_plume.frag",
                                         sf::Shader::Type::Fragment))
            printf("[WARN] exhaust_plume.frag shader load failed\n");
        m_plumeInited = true;
    }

    // ---- z_max: 轴向可见范围，alpha衰减到1/256以下截断 ----
    auto calcVisibleZ = [](float L_char, float alpha) -> float {
        if (alpha <= 1.f/256.f) return 0.f;
        return L_char * std::sqrt(256.f * alpha - 1.f);
    };
    float z_Br = calcVisibleZ(m_L_Br, m_alpha_Br);
    float z_O  = calcVisibleZ(m_L_O, m_alpha_O);
    float z_H  = calcVisibleZ(m_L_H, m_alpha_H);

    float kTanWidest  = std::max({m_k_tan_H, m_k_tan_O, m_k_tan_Br});
    float localMaxL    = std::max({z_Br, z_O, z_H}) + R_e + 80.f;
    float localMaxHalf = localMaxL * kTanWidest + R_e + 60.f;

    auto savedPos = m_state.nozzlePos;
    auto savedDir = m_state.direction;
    float angle   = std::atan2(savedDir.y, savedDir.x);
    float cosA    = std::cos(-angle);
    float sinA    = std::sin(-angle);

    // 屏幕四角 → 本地空间
    sf::Vector2f vs   = target.getView().getSize();
    sf::Vector2f vCtr = target.getView().getCenter();
    float hw = vs.x * 0.5f, hh = vs.y * 0.5f;
    sf::Vector2f wCorners[4] = {
        {vCtr.x - hw, vCtr.y - hh}, {vCtr.x + hw, vCtr.y - hh},
        {vCtr.x + hw, vCtr.y + hh}, {vCtr.x - hw, vCtr.y + hh}
    };
    float lxMin = 1e9f, lxMax = -1e9f, lyMin = 1e9f, lyMax = -1e9f;
    for (int i = 0; i < 4; ++i) {
        float dx = wCorners[i].x - savedPos.x;
        float dy = wCorners[i].y - savedPos.y;
        float lx = dx * cosA - dy * sinA;
        float ly = dx * sinA + dy * cosA;
        lxMin = std::min(lxMin, lx); lxMax = std::max(lxMax, lx);
        lyMin = std::min(lyMin, ly); lyMax = std::max(lyMax, ly);
    }
    lxMin = std::max(lxMin, 0.f);           lxMax = std::min(lxMax, localMaxL);
    lyMin = std::max(lyMin, -localMaxHalf); lyMax = std::min(lyMax, localMaxHalf);
    if (lxMin >= lxMax || lyMin >= lyMax) return;

    // ---- 构建世界空间 quad (本地矩形 → 旋转 → 世界) ----
    float cosAngle = std::cos(angle);
    float sinAngle = std::sin(angle);
    sf::Vector2f quadLocal[4] = {
        {lxMin, lyMin}, {lxMax, lyMin}, {lxMin, lyMax}, {lxMax, lyMax}
    };
    sf::VertexArray va(sf::PrimitiveType::TriangleStrip, 4);
    for (int i = 0; i < 4; ++i) {
        float wx = savedPos.x + quadLocal[i].x * cosAngle - quadLocal[i].y * sinAngle;
        float wy = savedPos.y + quadLocal[i].x * sinAngle + quadLocal[i].y * cosAngle;
        va[i].position  = {wx, wy};
        va[i].texCoords = {wx, wy};   // 世界坐标送入 shader
        va[i].color     = sf::Color::White;
    }

    // ---- 设置 shader 参数 ----
    auto toVec4 = [](sf::Color c) -> sf::Glsl::Vec4 {
        return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    };

    m_plumeShader.setUniform("nozzlePos",  savedPos);
    m_plumeShader.setUniform("exhaustDir", savedDir);
    m_plumeShader.setUniform("R_e",        R_e);

    m_plumeShader.setUniform("kTanWidest", kTanWidest);
    m_plumeShader.setUniform("k_tan_Br",   m_k_tan_Br);
    m_plumeShader.setUniform("k_tan_O",    m_k_tan_O);
    m_plumeShader.setUniform("k_tan_H",    m_k_tan_H);

    auto safeInvL2 = [](float L) -> float {
        return (L > 0.001f) ? 1.f / (L * L) : 0.f;
    };
    m_plumeShader.setUniform("invL2_Br", safeInvL2(m_L_Br));
    m_plumeShader.setUniform("invL2_O",  safeInvL2(m_L_O));
    m_plumeShader.setUniform("invL2_H",  safeInvL2(m_L_H));

    m_plumeShader.setUniform("alpha_Br", m_alpha_Br);
    m_plumeShader.setUniform("alpha_O",  m_alpha_O);
    m_plumeShader.setUniform("alpha_H",  m_alpha_H);

    m_plumeShader.setUniform("core_Br", toVec4(bremCore));
    m_plumeShader.setUniform("core_O",  toVec4(oCore));
    m_plumeShader.setUniform("core_H",  toVec4(hCore));

    m_plumeShader.setUniform("purpleAlpha",  purpleAlpha);
    m_plumeShader.setUniform("purpleThresh", purpleDarkThresh);
    m_plumeShader.setUniform("L_purple",     m_L_Br);
    m_plumeShader.setUniform("purpleCore",   toVec4(purpleCore));
    m_plumeShader.setUniform("purpleTip",    toVec4(purpleTip));

    // ---- 尾焰遮挡(阴影) uniform: 敌舰 位置+半宽 (CPU→shader) ----
    //    遮挡区 = 敌舰近侧(朝引擎)半圆帽 + 过引擎两切线(向远处张开); shader 内程序化求 umbra
    {
        constexpr int kMaxOcc = 16;
        int occCount = 0;
        sf::Glsl::Vec2 occCenter[kMaxOcc];
        float          occRadius[kMaxOcc];
        if (m_occluders) {
            for (const auto& o : *m_occluders) {
                if (occCount >= kMaxOcc) break;
                occCenter[occCount] = {o.center.x, o.center.y};
                occRadius[occCount] = o.radius;
                ++occCount;
            }
        }
        m_plumeShader.setUniform("u_occCount", occCount);
        m_plumeShader.setUniform("u_occHalfDist", occHalfDist);
        if (occCount > 0) {
            m_plumeShader.setUniformArray("u_occCenter", occCenter,
                                          static_cast<std::size_t>(occCount));
            m_plumeShader.setUniformArray("u_occRadius", occRadius,
                                          static_cast<std::size_t>(occCount));
        }
    }

    sf::RenderStates plumeStates;
    plumeStates.shader    = &m_plumeShader;
    plumeStates.blendMode = sf::BlendAdd;
    target.draw(va, plumeStates);

    // ==========================================================
    // Step 9: Bloom 泛光 (通用 BloomRenderer)
    // ==========================================================
    if (!m_bloom) {
        static BloomRenderer internalBloom;
        m_bloom = &internalBloom;
    }
    {
        float bloomSum = m_I0_H + m_I0_O + m_I0_Br;
        float bloomMax = (bloomSum > 0.f) ? std::log10(1.f + bloomSum) : 0.f;
        if (bloomMax > 0.f) {
            // 光晕亮度绑定尾焰可见度: 无尾焰 → 无光晕
            float plumeAlpha = (m_alpha_Br + m_alpha_O + m_alpha_H) / 3.f;

            BloomSource src;
            src.worldPos   = m_state.nozzlePos;
            src.brightness = bloomScale * std::sqrt(bloomMax) * plumeAlpha;
            src.radius     = bloomRadiusBase + bloomRadiusPerUnit * bloomMax;
            src.tint       = sf::Color{180, 130, 255, 255};   // 淡紫辉光

            m_bloom->add(src);
            m_bloom->draw(target);
            m_bloom->clear();
        }
    }
}

// ============================================================
// drawSplashes — 溅射层
// ============================================================
void JetExhaust::drawSplashes(sf::RenderTarget& target,
                              const std::vector<EnemySplashInfo>& enemies) const {
    if (!m_state.active) return;

    float halfRad = splashHalfAngle * 3.14159265f / 180.f;
    float cosHalf = std::cos(halfRad);

    for (const auto& enemy : enemies) {
        sf::Vector2f toEnemy = enemy.center - m_state.nozzlePos;
        float dist2 = toEnemy.x * toEnemy.x + toEnemy.y * toEnemy.y;
        if (dist2 < 1.f) continue;
        float dist = std::sqrt(dist2);
        if (dist > splashRange) continue;

        sf::Vector2f toDir = toEnemy / dist;
        if (toDir.x * m_state.direction.x + toDir.y * m_state.direction.y < cosHalf)
            continue;

        float totalFlow = m_state.plasmaFlow + m_state.waterFlow;
        float thrust    = totalFlow * m_state.ve;
        float jetPower  = 0.5f * totalFlow * m_state.ve * m_state.ve;

        // 长度 ∝ √(动压) → √(推力/r²) = √推力 / r
        float height = splashHeightScale * std::sqrt(thrust) / (dist + 1.f);
        if (height < 10.f) height = 10.f;

        float projW = computeProjectedWidth(enemy, m_state.direction);
        if (projW < 5.f) projW = 5.f;

        // 亮度 ∝ log(能流密度) → log(1 + P_jet / r²)
        float rawA = splashOpacityK * std::log10(1.f + jetPower / (dist2 + 1.f));
        uint8_t alpha = static_cast<uint8_t>(std::clamp(rawA, 0.f, 255.f));
        if (alpha < 5) continue;

        auto verts = computeSplashTrapezoid(
            m_state.nozzlePos, m_state.direction,
            enemy.center, projW, height);

        sf::VertexArray fan(sf::PrimitiveType::TriangleFan, 5);
        sf::Vector2f nearCenter = (verts[1] + verts[2]) * 0.5f;

        fan[0].position = nearCenter;
        fan[0].color    = {splashColor.r, splashColor.g, splashColor.b, alpha};
        fan[1].position = verts[1];
        fan[1].color    = {splashColor.r, splashColor.g, splashColor.b, alpha};
        fan[2].position = verts[0];
        fan[2].color    = {splashColor.r, splashColor.g, splashColor.b, 0};
        fan[3].position = verts[3];
        fan[3].color    = {splashColor.r, splashColor.g, splashColor.b, 0};
        fan[4].position = verts[2];
        fan[4].color    = {splashColor.r, splashColor.g, splashColor.b, alpha};

        sf::RenderStates states;
        states.blendMode = sf::BlendAdd;
        target.draw(fan, states);
    }
}
