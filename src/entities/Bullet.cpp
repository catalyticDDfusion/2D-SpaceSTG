#include "Bullet.h"
#include "../world/Bloom.h"
#include <cmath>
#include <algorithm>

static constexpr float PI = 3.14159265f;

Bullet::Bullet(sf::Vector2f pos, sf::Vector2f vel, int id,
               const Material* projMat, float radius_m, float length_m,
               int ownerType, sf::Color color,
               float initialAngle, float lifetime, float tracerWidth)
    : position(pos), prevPos(pos)
    , velocity(vel + sf::Vector2f(rand() % 30 - 15, rand() % 30 - 15))
    , m_color(color)
    , m_material(projMat)
    , m_length(length_m)
    , m_radius(radius_m)
    , m_tracerWidth(tracerWidth)
    , Id(id), ownerType(ownerType)
    , mTime(lifetime)
{
    // 历史预填出生点，使头几帧曳光退化为短点而非乱连
    for (int i = 0; i < 4; ++i) past[i] = position;

    // ★ 曳光核心统一 = 弹丸真实半径 ×10（替代旧的 per-弹种 tracerWidth，各处不再单独传）。
    m_tracerWidth = 1.f * m_radius;

    // ★ 本体矩形尺寸 = 物理长宽注入（长度×5、宽度=物理直径=半径×2）。
    //   仅兜底标记（亚像素、常不可见），曳光才是可见主体；穿透后弹芯缩短不在此体现。
    const float visW = 2.f * m_radius;     // 宽度 = 物理直径
    const float visL = m_length * 5.f;     // 长度 = 物理长度 ×5
    shape.setSize(sf::Vector2f(visW, visL));
    shape.setOrigin(sf::Vector2f(visW * 0.5f, visL * 0.5f));
    shape.setFillColor(color);
    shape.setPosition(position);

    if (initialAngle > -1e8f) {
        shape.setRotation(sf::degrees(initialAngle));
    } else {
        float a = std::atan2(velocity.y, velocity.x) * 180.f / 3.14159265f;
        shape.setRotation(sf::degrees(a + 90.f));
    }
}

void Bullet::ApplyPenetration(float exitLength_m, float plateDensity) {
    // exitLength 是装甲材料等效长度，换算回弹丸材料长度
    float newLength = exitLength_m * plateDensity / m_material->density;
    if (newLength >= m_length) return;  // 打到孔, 不变
    m_length = newLength;
}

void Bullet::update(float deltaTime) {
    if (m_dying) {
        if (!m_dyingHandled) {
            prevPos = position;
            pushPast(position);          // 记录最后一个实弹位置
            position = m_deathPos;       // 曳光延伸到命中点
            shape.setPosition(position);
            m_dyingHandled = true;
        } else {
            active = false;
        }
        return;
    }
    prevPos = position;
    pushPast(position);                  // 旧位置进入历史(t-1)
    position += velocity * deltaTime;
    shape.setPosition(position);
    mTime -= deltaTime;
    if (mTime <= 0.f) active = false;
}

void Bullet::draw(sf::RenderWindow& window) const {
    window.draw(shape);
}

void Bullet::addBloom(BloomRenderer& bloom) const {
    if (!active) return;
    float base = (ownerType == 0) ? 2.0f : 0.7f;
    // ★ 寿命末尾淡出：剩余寿命 <1.s 时亮度线性 1→0（乘性，适配任意初始亮度）
    base *= std::clamp(mTime / 1.f, 0.f, 1.f);
    if (base <= 0.01f) return;

    // 头部(当前位置)最亮，向 4 个历史点线性降到 0：权重 100/75/50/25/0
    const float w[5] = {1.f, 0.9f, 0.7f, 0.4f, 0.f};
    const float headLevel = std::min(base, 1.f);   // 头饱和保护, 保留渐变

    sf::Vector2f pts[5];  pts[0] = position;
    std::uint8_t alpha[5]; alpha[0] = static_cast<std::uint8_t>(255.f * headLevel);
    for (int i = 1; i < 5; ++i) {
        pts[i] = past[i - 1];
        alpha[i] = static_cast<std::uint8_t>(255.f * headLevel * w[i]);
    }
    bloom.addBatchedRibbon(pts, alpha, m_color, m_tracerWidth);
}

sf::FloatRect Bullet::GetAABB() const {
    float minX = std::min(prevPos.x, position.x) - RADIUS;
    float minY = std::min(prevPos.y, position.y) - RADIUS;
    float maxX = std::max(prevPos.x, position.x) + RADIUS;
    float maxY = std::max(prevPos.y, position.y) + RADIUS;
    return sf::FloatRect({minX, minY}, {maxX - minX, maxY - minY});
}
