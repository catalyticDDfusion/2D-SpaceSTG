#include "Armor.h"

sf::FloatRect Armor::GetAABB() const
{
    if (m_plates.empty())
        return sf::FloatRect();

    sf::Transform t = getTransform();

    sf::Vector2f first = t.transformPoint(m_plates[0].localA);
    float minX = first.x, minY = first.y;
    float maxX = first.x, maxY = first.y;

    for (const auto& plate : m_plates)
    {
        for (const auto& localPt : {plate.localA, plate.localB})
        {
            sf::Vector2f wp = t.transformPoint(localPt);
            minX = std::min(minX, wp.x);
            minY = std::min(minY, wp.y);
            maxX = std::max(maxX, wp.x);
            maxY = std::max(maxY, wp.y);
        }
    }

    return sf::FloatRect({minX, minY}, {maxX - minX, maxY - minY});
}

sf::Color Armor::GetPlateColor(const ArmorPlate& plate) const
{
    if (plate.IsDestroyed())
        return sf::Color(30, 30, 30);

    float ratio = plate.hp / plate.maxHp;

    if (plate.moduleId >= 0 && plate.moduleId < static_cast<int>(m_modules.size()))
    {
        // 模块甲片：用模块颜色，按 HP 比例从暗到亮
        const sf::Color& base = m_modules[plate.moduleId].color;
        float factor = 0.35f + 0.65f * ratio;
        return sf::Color(
            static_cast<std::uint8_t>(base.r * factor),
            static_cast<std::uint8_t>(base.g * factor),
            static_cast<std::uint8_t>(base.b * factor),
            base.a);
    }

    // 外壳甲片：标准 HP 色阶
    if (ratio > 0.66f)       return sf::Color::Green;
    else if (ratio > 0.33f)  return sf::Color::Yellow;
    else                     return sf::Color::Red;
}

void Armor::Draw(sf::RenderWindow& window) const
{
    sf::Transform t = getTransform();

    for (const auto& plate : m_plates)
    {
        sf::Vertex line[2];
        line[0].position = t.transformPoint(plate.localA);
        line[0].color    = GetPlateColor(plate);
        line[1].position = t.transformPoint(plate.localB);
        line[1].color    = GetPlateColor(plate);
        window.draw(line, 2, sf::PrimitiveType::Lines);
    }
}
