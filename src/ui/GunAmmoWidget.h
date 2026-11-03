#pragma once
#include <SFML/Graphics.hpp>
#include <string>
#include <vector>
#include "../contract/TelemetrySnapshot.h"
#include "Widget.h"   // TextRender

// ============================================================
// GunAmmoWidget — 主炮弹种竖条（前端视觉测试）
// ============================================================
// 一个弹种一根竖粗条：左上角切角的长方形（convex 五边形）。
// 上方弹种名，下方余量百分比；填充从底部向上。
// ============================================================
class GunAmmoWidget {
public:
    void setData(const TelemetrySnapshot::TurretStatus* turret);
    void clear();
    void setPosition(const sf::Vector2f& topLeft) { m_pos = topLeft; }

    bool  visible() const { return m_visible; }
    float width()   const { return m_totalW; }
    float height()  const { return m_totalH; }

    void render(sf::RenderWindow& window);

private:
    struct Slot {
        std::string name;
        float ammo = 0.f;
        float cap  = 0.f;
        bool  selected = false;
    };

    std::vector<Slot>    m_slots;
    bool                 m_alive = false;
    bool                 m_visible = false;
    sf::Vector2f         m_pos{0.f, 0.f};
    float                m_totalW = 0.f;
    float                m_totalH = 0.f;
    std::vector<TextRender> m_nameText;
    std::vector<TextRender> m_pctText;
};
