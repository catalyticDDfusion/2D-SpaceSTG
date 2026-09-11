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
    float opacity       = 0.5f;
    sf::Color color     = {255, 240, 200, 255};
};

class ExhaustImpingement {
public:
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

private:
    std::vector<ImpingementData> m_data;
    mutable sf::Shader m_shader;
    mutable bool       m_shaderReady = false;

    static float calcEnemySigma(const ShipEntity& enemy, sf::Vector2f exhaustDir);
};
