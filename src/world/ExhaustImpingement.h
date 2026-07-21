#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <list>

class ShipEnemy;
class ShipPlayer;
struct ExhaustState;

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
    float kFluxToAlpha = 6e-4f;
    float kDynToLength = 40.f;
    float maxOpacity   = 0.8f;
    sf::Color color    = {255, 240, 200, 255};

    void update(const ShipPlayer& player,
                const std::list<ShipEnemy>& enemies,
                float jetPower, float thrustForce,
                const ExhaustState& es);

    void draw(sf::RenderTarget& target);
    void clear();

private:
    std::vector<ImpingementData> m_data;
    mutable sf::Shader m_shader;
    mutable bool       m_shaderReady = false;

    static float calcEnemySigma(const ShipEnemy& enemy, sf::Vector2f exhaustDir);
    static void  calcDivergence(const ExhaustState& es, float& tanO, float& tanH);
};
