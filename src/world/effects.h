#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

struct Particle {
    sf::Vector2f position;
    sf::Vector2f velocity;
    float maxLifetime;
    float lifetime;
    sf::Color color;
    float size;      // 光晕半宽（★屏幕像素，不是世界单位；见 ParticleSystem::draw）
    // ★ 原 rotation / rotSpeed 已删除：绘制是轴对齐采样（圆形光晕旋转不可见），
    //   这两个字段每帧只被写、从未被读 —— 纯死代码（省 8B/粒子 + 每帧 2 次浮点运算）。
};

class ParticleSystem {
public:
    std::vector<Particle> particles;

    // 发射粒子
    // pos: 出生基础位置
    // emitterVelocity: 继承的速度
    // direction: 喷射基础方向(被归一化的向量)
    // spreadAngle: 散射角度(度数)
    // baseSpeed: 喷射相对速度
    // speedVar: 速度波动范围
    // count: 喷射的粒子数
    // avgLifetime: 平均存活时间
    // countAndColor: (可按需添加颜色)
    void emit(sf::Vector2f pos, sf::Vector2f emitterVelocity, sf::Vector2f direction, float spreadAngle, float baseSpeed, float speedVar, int count, float avgLifetime, float lifeVar, sf::Color color);

    void update(float dt);

    // ★ 形参由 sf::RenderWindow 放宽为 sf::RenderTarget：绘制需要 target 的像素尺寸
    //   与当前 view，才能把 size 从「屏幕像素」换算回世界单位（详见 .cpp 顶部说明）。
    void draw(sf::RenderTarget& target) const;

private:
    // ★ 持久化顶点缓冲：每帧只改内容、不重新分配（复用 capacity）。
    //   draw 为 const，此缓冲是纯缓存 → mutable。
    mutable sf::VertexArray m_quadBuf{sf::PrimitiveType::Triangles};
};

// ParticleSystem 现在由 Game/PlayingState 持有，通过依赖注入访问。
// 需要发射粒子的类通过构造函数或 setter 接收 ParticleSystem*。
