#pragma once
#include "ExhaustImpingement.h"
#include <SFML/Graphics.hpp>
#include <cstdint>
#include <vector>

struct BattleWorld;

// ============================================================
// NuclearExplosionSystem — 真空核爆的局域表现层
// ============================================================
// 纯视觉：爆心随起爆物体速度漂移，以过曝闪光为主体，不参与伤害计算。
// 全屏过曝由 ScreenFlash 负责；本类画世界中的白核、电弧青泛光、横向拉丝、
// 脉冲辐射环、冷靛余辉与屏幕传感器的 1~2px 辐射雪花。
class NuclearExplosionSystem {
public:
    static NuclearExplosionSystem& getInstance();

    void setObserver(sf::Vector2f position, sf::Vector2f velocity) {
        m_observerPosition = position;
        m_observerVelocity = velocity;
    }
    void trigger(sf::Vector2f worldPos, float yield_J);
    void update(float dt);
    void addAblation(const BattleWorld& world, ExhaustImpingement& impingement);
    void draw(sf::RenderTarget& target) const;
    void drawSensorSnow(sf::RenderTarget& target) const;
    float sensorOverload(const sf::FloatRect& viewRect) const;
    void clear();

private:
    NuclearExplosionSystem() = default;

    struct Explosion {
        sf::Vector2f origin;          // 物理起爆点：烧蚀辐射源固定在世界该点
        sf::Vector2f visualVelocity;  // 视觉余辉继承的玩家速度（观察者参考系）
        float age = 0.f;
        float sizeScale = 1.f;
        std::uint32_t seed = 0;
        float sensorNoise = 0.f;     // 全屏辐射噪点强度：当量√ × 1/观察者距离
        // 烧蚀焰生成时快照（索引 = 敌舰在 world.enemies 中的下标）；
        // 之后只更新中心并衰减 opacity，方向/宽度/尾长不再重算。
        std::vector<ImpingementData> ablations;
        bool ablationsCaptured = false;
    };

    std::vector<Explosion> m_explosions;
    struct PendingNukeSound {
        float remaining_s = 0.f;
        float volume = 0.f;
        float pitch = 1.f;
    };
    // 核爆声按冲击波抵达延迟入队，随模拟时间推进后再播放。
    std::vector<PendingNukeSound> m_pendingSounds;
    sf::Vector2f m_observerPosition{0.f, 0.f};
    sf::Vector2f m_observerVelocity{0.f, 0.f};
    std::uint32_t m_nextSeed = 1;
    std::uint32_t m_frameCounter = 0;
    mutable sf::VertexArray m_vertices{sf::PrimitiveType::Triangles};
    mutable sf::VertexArray m_snowPoints{sf::PrimitiveType::Points};
    mutable sf::VertexArray m_snowQuads{sf::PrimitiveType::Triangles};
};
