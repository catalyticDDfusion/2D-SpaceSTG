#pragma once
#include "../system/armor/Material.h"
#include <SFML/Graphics.hpp>

class BloomRenderer;

class Bullet {
public:
    Bullet(sf::Vector2f pos, sf::Vector2f vel, int id,
           const Material* projMat, float radius_m, float length_m,
           int ownerType, sf::Color color = sf::Color::Yellow,
           float initialAngle = -1e9f, float lifetime = 6.f,
           float tracerWidth = 8.f);

    void update(float deltaTime);
    void draw(sf::RenderWindow& window) const;

    // --- 光晕 ---
    void addBloom(BloomRenderer& bloom) const;

    // --- 碰撞系统接口 ---
    sf::FloatRect  GetAABB() const;
    sf::Vector2f   GetPosition()         const { return position; }
    sf::Vector2f   GetVelocity()         const { return velocity; }
    sf::Vector2f   GetPrevPosition()     const { return prevPos; }
    bool           IsAlive()             const { return active && !m_dying; }
    void           Kill()                      { m_dying = true; }

    // 命中时记录世界坐标死亡点（曳光延伸到命中点）
    void SetDeathPos(sf::Vector2f p) { m_deathPos = p; }

    // --- 投射物几何 (供碰撞系统 crater 计算) ---
    float GetMass()        const { return m_material->density * 3.14159265f * m_radius * m_radius * m_length; }
    float GetDensity()     const { return m_material->density; }
    float GetLength()      const { return m_length; }
    float GetRadius()      const { return m_radius; }
    const Material* GetMaterial() const { return m_material; }

    // --- 穿透后缩短弹芯 ---
    // exitLength_m: 弹丸残余长度 (装甲材料等效)
    // plateDensity: 被穿透甲板的材料密度
    void ApplyPenetration(float exitLength_m, float plateDensity);

    int   getId()        const { return Id; }
    int   getOwnerType() const { return ownerType; }
    float getTracerWidth() const { return m_tracerWidth; }

    bool active = true;

private:
    // 把 p 压进历史头部(past[0]=最新), 整体后移、最旧顶出
    void pushPast(sf::Vector2f p) {
        for (int i = 3; i > 0; --i) past[i] = past[i - 1];
        past[0] = p;
    }

    sf::RectangleShape shape;
    sf::Vector2f position;
    sf::Vector2f prevPos;            // 上帧位置 (轨迹AABB)
    sf::Vector2f past[4];            // 近 4 格历史坐标 (past[0]最近), 曳光用
    sf::Vector2f velocity;
    sf::Color  m_color;              // 弹体颜色 (曳光用)
    const Material* m_material;
    float m_length;                  // 弹芯长度 (m), 穿透后缩短
    float m_radius;                  // 弹芯半径 (m), 不变
    float m_tracerWidth;             // 曳光半宽 (世界单位)
    int   Id;
    int   ownerType;
    float mTime = 6.f;

    // ── 死亡帧 (命中后曳光延伸, 两帧删除) ──
    bool m_dying          = false;
    bool m_dyingHandled   = false;   // 死亡帧已定位/渲染
    sf::Vector2f m_deathPos;

    static constexpr float RADIUS = 3.f;
};
