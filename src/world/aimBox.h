#pragma once
#include <SFML/Graphics.hpp>

class ShipPlayer;

class AimBox {
protected:
    sf::Vector2f targetPos;
    sf::Vector2f targetVel;
    float transparency = 0.5f;
    bool getOffScreenEdge(const sf::View& view, sf::Vector2f& edgePos, sf::Vector2f& dir, float paddingTarget) const;

public:
    AimBox() {}
    virtual ~AimBox() = default;

    virtual void update(sf::Vector2f pos, sf::Vector2f vel) {
        targetPos = pos;
        targetVel = vel;
    }

    virtual void draw(sf::RenderWindow& window, float zoom,
                       const ShipPlayer& player,
                       sf::Vector2f mouseWorldPos = {}) = 0;
};

class EnemyAimBox : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipPlayer& player, sf::Vector2f = {}) override;
};

class MissileAimBox : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipPlayer& player, sf::Vector2f = {}) override;
};

class myMissileAimBox : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipPlayer& player, sf::Vector2f = {}) override;
};

class myPos : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipPlayer& player, sf::Vector2f mouseWorldPos = {}) override;
};

// 鼠标十字指示器 — 非 AimBox 语义，独立方法
class MouseCrosshair {
public:
    void drawAt(sf::RenderWindow& window, float scale = 1.f);
};

// ============================================================
// LockIndicator — 锁定目标悬浮三角标
// ============================================================
// 在锁定目标头顶绘制浮动倒三角 ▼（空心线段，sin 波浮动）
class LockIndicator {
public:
    void setTarget(sf::Vector2f pos);
    void clearTarget();
    void update(float dt);
    void draw(sf::RenderWindow& window, float zoom);

private:
    bool m_active = false;
    sf::Vector2f m_targetPos;
    float m_bobTimer = 0.f;
};