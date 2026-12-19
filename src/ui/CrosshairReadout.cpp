#include "CrosshairReadout.h"
#include "UiMath.h"              // ui::firstMainGunSlot / ui::percentCeil
#include "layout/DefaultLayout.h"
#include "../core/Palette.h"
#include <cstdio>
#include <algorithm>

float CrosshairReadout::prepareLines(const TelemetrySnapshot& snap) {
    using namespace CrosshairReadoutLayout;

    // ── 主炮：首门的当前槽（与 HUD 同一取用点）──
    const char* gunName = "--";
    float gunRatio = 0.f;
    if (const auto* s = ui::firstMainGunSlot(snap)) {
        gunName = (s->name && s->name[0]) ? s->name : "--";
        if (s->capacity > 0.f)
            gunRatio = std::clamp(s->ammo / s->capacity, 0.f, 1.f);
    }

    // ── 反舰 / 拦截：当前大条选中的弹型；没有选中则退回首个候选 ──
    const TelemetrySnapshot::MissileTypeStatus* asmS = nullptr;
    const TelemetrySnapshot::MissileTypeStatus* intS = nullptr;
    for (const auto& m : snap.missiles) {
        if (m.asmSelected && !asmS)         asmS = &m;
        if (m.interceptorSelected && !intS) intS = &m;
    }
    if (!asmS) {
        for (const auto& m : snap.missiles)
            if (m.asmCandidate) { asmS = &m; break; }
    }
    if (!intS) {
        for (const auto& m : snap.missiles)
            if (m.interceptorCandidate) { intS = &m; break; }
    }

    auto ratioOf = [](int count, int capacity) {
        return capacity > 0
            ? std::clamp(static_cast<float>(count) / static_cast<float>(capacity), 0.f, 1.f)
            : 0.f;
    };
    m_ratio[0] = gunRatio;
    m_ratio[1] = asmS ? ratioOf(asmS->count, asmS->capacity) : 0.f;
    m_ratio[2] = intS ? ratioOf(intS->count, intS->capacity) : 0.f;

    char buf[3][64];
    std::snprintf(buf[0], sizeof buf[0], "GUN  %-4s",
                  (gunName && gunName[0]) ? gunName : "--");
    std::snprintf(buf[1], sizeof buf[1], "ASM  %-4s",
                  (asmS && asmS->name && asmS->name[0]) ? asmS->name : "--");
    std::snprintf(buf[2], sizeof buf[2], "INT  %-4s",
                  (intS && intS->name && intS->name[0]) ? intS->name : "--");

    // 弹药名占一列，三条滑条起点对齐；总宽决定鼠标贴边时的夹取范围。
    m_prefixW = 0.f;
    for (int i = 0; i < 3; ++i) {
        m_lines[i].setCharacterSize(FONT);
        m_lines[i].setText(buf[i]);
        m_prefixW = std::max(m_prefixW, m_lines[i].getLocalBounds().size.x);
    }
    char aimBuf[32];
    std::snprintf(aimBuf, sizeof aimBuf, "AIM %s",
                  snap.aimModeLabel ? snap.aimModeLabel : "MANUAL");
    m_aim.setCharacterSize(FONT);
    m_aim.setText(aimBuf);
    const float aimW = m_aim.getLocalBounds().size.x;
    return m_prefixW + BAR_GAP + BAR_W + AIM_GAP + aimW;
}

void CrosshairReadout::drawLines(sf::RenderWindow& window, sf::Vector2f topLeft) {
    using namespace CrosshairReadoutLayout;
    const float barX = topLeft.x + m_prefixW + BAR_GAP;
    for (int i = 0; i < 3; ++i) {
        const float yc = topLeft.y + (static_cast<float>(i) + 0.5f) * LINE_H;
        m_lines[i].setColor(COLOR);
        m_lines[i].setLeftCentered({topLeft.x, yc});
        m_lines[i].draw(window);

        sf::RectangleShape track({BAR_W, BAR_H});
        track.setPosition({barX, yc - BAR_H * 0.5f});
        track.setFillColor(BAR_TRACK);
        window.draw(track);
        const float fillW = BAR_W * m_ratio[i];
        if (fillW > 0.f) {
            sf::RectangleShape fill({fillW, BAR_H});
            fill.setPosition({barX, yc - BAR_H * 0.5f});
            fill.setFillColor(COLOR);
            window.draw(fill);
        }
    }
    m_aim.setColor(COLOR);
    m_aim.setLeftCentered({barX + BAR_W + AIM_GAP, topLeft.y + LINE_H * 0.5f});
    m_aim.draw(window);
}

void CrosshairReadout::draw(sf::RenderWindow& window, const TelemetrySnapshot& snap) {
    using namespace CrosshairReadoutLayout;
    const float blockW = prepareLines(snap);

    const sf::Vector2u ws = window.getSize();
    const sf::Vector2i mp  = sf::Mouse::getPosition(window);
    const float x = std::clamp(static_cast<float>(mp.x) + DX,
                               HUDLayout::SCREEN_MARGIN,
                               std::max(HUDLayout::SCREEN_MARGIN,
                                        static_cast<float>(ws.x) - HUDLayout::SCREEN_MARGIN - blockW));
    const float y = std::clamp(static_cast<float>(mp.y) + DY,
                               HUDLayout::SCREEN_MARGIN,
                               std::max(HUDLayout::SCREEN_MARGIN,
                                        static_cast<float>(ws.y) - HUDLayout::SCREEN_MARGIN
                                            - 3.f * LINE_H));
    drawLines(window, {x, y});
}

void CrosshairReadout::drawAt(sf::RenderWindow& window, const TelemetrySnapshot& snap,
                              sf::Vector2f topLeft) {
    prepareLines(snap);
    drawLines(window, topLeft);
}
