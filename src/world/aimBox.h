#pragma once
#include <SFML/Graphics.hpp>

class ShipEntity;
class Body;

class AimBox {
protected:
    sf::Vector2f targetPos;
    sf::Vector2f targetVel;
    float transparency = 0.5f;
    Body* m_owner = nullptr;
    bool getOffScreenEdge(const sf::View& view, sf::Vector2f& edgePos, sf::Vector2f& dir, float paddingTarget) const;

    // 命中检测缓存：每帧 render 时重建，hitTest 遍历
    std::vector<std::pair<Body*, sf::Vector2f>> m_hitCache;

public:
    AimBox() {}
    virtual ~AimBox() = default;

    virtual void update(sf::Vector2f pos, sf::Vector2f vel, Body* owner = nullptr) {
        targetPos = pos;
        targetVel = vel;
        m_owner   = owner;
    }

    // 每帧 render 前清空缓存
    void beginHitFrame() { m_hitCache.clear(); }

    // render 循环中逐个喂入（screenPos = window.mapCoordsToPixel(enemy.pos)）
    void feedHitTarget(sf::Vector2f screenPos) {
        if (m_owner)
            m_hitCache.push_back({m_owner, screenPos});
    }

    // 屏幕空间命中检测：遍历帧内缓存的全部目标，距离 < 30px 即命中
    Body* hitTest(sf::Vector2i screenPos) const;

    virtual void draw(sf::RenderWindow& window, float zoom,
                       const ShipEntity& ship,
                       sf::Vector2f mouseWorldPos = {}) = 0;
};

class enemyAimBox : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;

    // 锁定标记（在 draw 后调用，若此敌舰是锁定目标则绘制）
    void drawLockMarker(sf::RenderWindow& window, float zoom) const;
};

class enemyMissileAimBox : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;
};

class playerMissileBox : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;
};

// 残骸（中立目标, ownerType −1, 敌舰死亡后永久保留）：空心白色正方形
class debrisBox : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipEntity& ship, sf::Vector2f = {}) override;
};

class playerBox : public AimBox {
public:
    void draw(sf::RenderWindow& window, float zoom,
              const ShipEntity& ship, sf::Vector2f mouseWorldPos = {}) override;
};

// 鼠标十字指示器 — 非 AimBox 语义，独立方法
class MouseCrosshair {
public:
    void drawAt(sf::RenderWindow& window, float scale = 1.f);
};
