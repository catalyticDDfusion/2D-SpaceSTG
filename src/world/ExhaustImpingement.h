#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class ShipEnemy;
class ShipEntity;

struct ImpingementData {
    sf::Vector2f exhaustDir;
    sf::Vector2f enemyCenter;
    float sigma_enemy   = 20.f;
    float plumeLength   = 50.f;
    float tanHalfAngle  = 0.1f;
    float sourceDistance = 0.f;   // 有效点光源距离（保证锥边与舰体圆盘相切）
    float opacity       = 0.5f;
    sf::Color color     = {255, 240, 200, 255};
};

class ExhaustImpingement {
public:
    // 烧蚀尾流按点光源照射圆盘后的亮阴影锥计算；总张角上限 120°（半角 60°）。
    static constexpr float kMaxTailHalfAngleDeg = 60.f;

    float baseLength   = 15.f;
    float kFluxToAlpha = 2e-3f;
    float kDynToLength = 40.f;
    float maxOpacity   = 0.8f;
    sf::Color color    = {255, 240, 200, 255};

    void update(const ShipEntity& player,
                const std::list<ShipEnemy>& enemies,
                float jetPower, float thrustForce,
                float tanO, float tanH);

    void draw(sf::RenderTarget& target);
    void clear();
    // 供外部读取本帧遮挡数据 (位置+半宽), 用于尾焰阴影
    const std::vector<ImpingementData>& data() const { return m_data; }

    // 点光源辐射烧蚀：生成时按爆心与目标位姿算好几何，之后由调用方更新中心并按年龄衰减。
    static ImpingementData makeRadiationAblation(const ShipEntity& target,
                                                 sf::Vector2f source,
                                                 float opacity, float plumeLength,
                                                 sf::Color color);
    void addRadiationAblation(const ImpingementData& data);
    static float calcEnemySigma(const ShipEntity& enemy, sf::Vector2f dir);
    static float shadowSourceDistance(float sigma, float distance);
    static float shadowConeTan(float sigma, float distance);

private:
    std::vector<ImpingementData> m_data;
    mutable sf::Shader m_shader;
    mutable bool       m_shaderReady = false;

};
