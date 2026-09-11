#pragma once
#include <SFML/Graphics.hpp>
#include <array>
#include <vector>

class BloomRenderer;

// ============================================================
// ExhaustState — 引擎→渲染 数据桥
// ============================================================
struct ExhaustState {
    sf::Vector2f nozzlePos;
    sf::Vector2f direction;        // 喷流方向 (单位, 背离船体)
    float ve            = 0.f;     // 排气速度 m/s
    float frozenness    = 0.f;     // 0=连续流, 1=冻结流 (来自 nozzle Kn 桥接)
    float plasmaFlow    = 0.f;     // 氘质量流率 kg/s (= m_D)
    float waterFlow     = 0.f;     // 注水质量流率 kg/s (= m_W)
    float R_exit        = 0.f;     // 喷口半径 m (= R_e)
    float T_mix_K       = 0.f;     // 混合气滞止温度 K (用于扩张角计算)
    bool  active        = false;
};

// ============================================================
// EnemySplashInfo — 溅射判定输入
// ============================================================
struct EnemySplashInfo {
    sf::Vector2f  center;
    sf::FloatRect aabb;
    float         facingAngleDeg;
};

// ============================================================
// ExhaustOccluder — 尾焰遮挡(阴影)输入: 敌舰位置 + 横向半宽
// ============================================================
struct ExhaustOccluder {
    sf::Vector2f center;
    float        radius = 0.f;   // 敌舰横向半宽 (= 烧蚀 sigma_enemy)
};

// ============================================================
// JetExhaust — 尾焰渲染器
// ============================================================
class JetExhaust {
public:
    // ==========================================================
    // ★ 美术参数 (Art Parameters)
    // ==========================================================

    // ---- 电离与发散角 ----
    float Z_O           = 2.0f;     // 氧平均游离电荷 (加水后亮度暴增倍率)
    float Theta_Frozen  = 0.035f;   // 冻结流几何发散角 tan (≈2°)
    float densityNorm   = 1e7f;     // 密度归一化 (质量数→I₀量级桥接)

    // ---- 三图层亮度系数 ----
    float C_H           = 2.0f;     // 氢图层 (粉, Balmer Hα)
    float C_O           = 5.0f;     // 氧图层 (青绿, 谱线强→系数高)
    float C_Br          = 0.5f;     // 轫致辐射层 (蓝白核心)

    // ---- 衰减与可见性 ----
    float I_min         = 0.001f;   // 最小可见亮度阈值
    float p_H           = 3.0f;     // 氢衰减指数 (统一 p 消除层纹)
    float p_O           = 3.0f;     // 氧衰减指数
    float p_Br          = 3.0f;     // 轫致辐射衰减指数

    // ---- I₀ → alpha 映射 ----
    float kAlpha        = 0.1f;    // α = clamp(kAlpha × log₁₀(1+I₀), 0, 1)

    // ---- 长度 clamp (世界单位 m) ----
    float L_min         = 2.f;      // 最短可见长度
    float L_max         = 20000.f;   // 最长可见长度

    // ---- 方向性渲染 ----
    // (coneAngleScale/blurSigmaScale 已移除 — 现用每层独立 k_tan
    //  配合二次反比轴向衰减, 无需美学收窄)

    // ---- 轫致辐射层 (蓝白) ----
    sf::Color bremCore{200, 220, 255, 255};
    sf::Color bremTip {150, 180, 250,   0};

    // ---- H 层 (氘氕, 粉色 Balmer) ----
    sf::Color hCore{255, 80, 140, 255};
    sf::Color hTip {255, 40,  80,   0};

    // ---- O 层 (氧杂质, 蓝绿) ----
    sf::Color oCore{ 80, 180, 255, 255};
    sf::Color oTip { 60, 140, 220,   0};

    // ---- 紫色辉光 (非物理, 三层都暗时补光) ----
    float purpleDarkThresh = 0.05f;  // Σα < 此值触发
    float purpleAlphaMax   = 0.04f;  // 非常暗的底色
    sf::Color purpleCore{180, 60, 255, 255};
    sf::Color purpleTip {120, 30, 200,   0};

    // ---- 溅射 ----
    float splashHalfAngle    = 30.f;
    float splashRange        = 1200.f;
    float splashHeightScale  = 10.f;
    float splashOpacityK     = 20.f;
    sf::Color splashColor{255, 240, 180, 255};

    // ---- Bloom 泛光 ----
    float bloomScale         = 4.0f;
    float bloomRadiusBase    = 1.f;
    float bloomRadiusPerUnit = 10.f;
    float bloomBlurBase      = 10.f;
    float bloomBlurPerUnit   = 15.f;
    float bloomZoomPower     = -0.2f;

    // ---- 尾焰遮挡(阴影) ----
    float occHalfDist = 1500.f;   // 纵向二次反比衰减的半强度距离 (m): 离开敌舰中心 s=occHalfDist 处遮挡减半

    // ---- 接口 ----
    void setState(const ExhaustState& s);
    // 尾焰遮挡(阴影): 指向世界持有的敌舰遮挡列表(每帧更新), 空/空指针=无遮挡
    void setOccluders(const std::vector<ExhaustOccluder>* occluders) { m_occluders = occluders; }
    void draw(sf::RenderTarget& target);
    void drawSplashes(sf::RenderTarget& target,
                      const std::vector<EnemySplashInfo>& enemies) const;
    void setBloom(BloomRenderer* b) { m_bloom = b; }
    float getTanO() const { return m_k_tan_O; }  // 小角度≈发散半角(rad)
    float getTanH() const { return m_k_tan_H; }

private:
    ExhaustState m_state;

    // 敌舰遮挡(阴影)列表指针 (世界持有, 每帧更新; 不拥有)
    const std::vector<ExhaustOccluder>* m_occluders = nullptr;

    // ---- 物理中间量 (draw 内计算) ----
    float m_k_tan_H  = 0.f;   // H 层发散角正切
    float m_k_tan_O  = 0.f;   // O 层发散角正切
    float m_k_tan_Br = 0.f;   // Brem 层发散角正切
    float m_I0_H     = 0.f;   // H 层喷口亮度
    float m_I0_O     = 0.f;   // O 层喷口亮度
    float m_I0_Br    = 0.f;   // Brem 层喷口亮度
    float m_L_H      = 0.f;   // H 层可见长度 (m)
    float m_L_O      = 0.f;   // O 层可见长度 (m)
    float m_L_Br     = 0.f;   // Brem 层可见长度 (m)
    float m_alpha_H  = 0.f;   // H 层核心 alpha
    float m_alpha_O  = 0.f;   // O 层核心 alpha
    float m_alpha_Br = 0.f;   // Brem 层核心 alpha

    // ---- 渲染辅助 ----
    void drawLayer(sf::RenderTarget& target, float exitRadius, float length,
                   float halfAngleDeg, sf::Color core, sf::Color tip,
                   float alphaScale) const;

    void drawPurpleGlow(sf::RenderTarget& target, float exitRadius, float length,
                        float halfAngleDeg, float alpha) const;

    static std::array<sf::Vector2f, 4> computeSplashTrapezoid(
        sf::Vector2f nozzlePos, sf::Vector2f exhaustDir,
        sf::Vector2f enemyCenter, float projWidth, float height);

    static float computeProjectedWidth(const EnemySplashInfo& enemy,
                                       sf::Vector2f exhaustDir);

    // ---- 物理计算 ----
    static float calcLength(float I0, float p, float k_tan, float R_e, float I_min);

    // ---- Bloom (通用光晕渲染器) ----
    mutable BloomRenderer* m_bloom = nullptr;

    // ---- 连续函数尾焰 (lazy-init) ----
    mutable sf::Shader m_plumeShader;
    mutable bool       m_plumeInited = false;
};
