#include "CrosshairReadout.h"
#include "UiMath.h"              // ui::firstMainGunSlot / ui::percentCeil
#include "layout/DefaultLayout.h"
#include <cstdio>
#include <algorithm>

void CrosshairReadout::draw(sf::RenderWindow& window, const TelemetrySnapshot& snap) {
    using namespace CrosshairReadoutLayout;

    // ── 主炮：首门的当前槽（与 HUD 同一取用点、同一百分比口径）──
    const char* gunName = "--";
    int gunAmmo = 0, gunCap = 0, gunPct = 0;
    if (const auto* s = ui::firstMainGunSlot(snap)) {
        gunName = (s->name && s->name[0]) ? s->name : "--";
        gunAmmo = static_cast<int>(s->ammo);
        gunCap  = static_cast<int>(s->capacity);
        gunPct  = ui::percentCeil(gunAmmo, gunCap);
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

    char buf[3][192];
    std::snprintf(buf[0], sizeof buf[0], "GUN  %-4s %6d/%-6d %3d%%  %s",
                  gunName, gunAmmo, gunCap, gunPct,
                  snap.autoAim ? "AIM ON" : "AIM OFF");
    if (asmS) {
        std::snprintf(buf[1], sizeof buf[1], "ASM  %-4s %6d/%-6d %3d%%",
                      asmS->name, asmS->count, asmS->capacity,
                      ui::percentCeil(asmS->count, asmS->capacity));
    } else {
        std::snprintf(buf[1], sizeof buf[1], "ASM  --");
    }
    if (intS) {
        std::snprintf(buf[2], sizeof buf[2], "INT  %-4s %6d/%-6d %3d%%",
                      intS->name, intS->count, intS->capacity,
                      ui::percentCeil(intS->count, intS->capacity));
    } else {
        std::snprintf(buf[2], sizeof buf[2], "INT  --");
    }

    // 量出三行里最宽的一行，再把整个块夹进屏幕（鼠标贴左边/上边时不再画到屏外）
    float blockW = 0.f;
    for (int i = 0; i < 3; ++i) {
        m_lines[i].setCharacterSize(FONT);
        m_lines[i].setText(buf[i]);
        blockW = std::max(blockW, m_lines[i].getLocalBounds().size.x);
    }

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
    for (int i = 0; i < 3; ++i) {
        m_lines[i].setColor(COLOR);
        m_lines[i].setPosition({x, y + static_cast<float>(i) * LINE_H});
        m_lines[i].draw(window);
    }
}
