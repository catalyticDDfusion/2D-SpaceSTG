#include "CrosshairReadout.h"
#include "UiMath.h"              // ui::firstMainGunSlot / ui::percentCeil
#include "layout/DefaultLayout.h"
#include <cstdio>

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
    std::snprintf(buf[0], sizeof buf[0], "主炮  %s  %d/%d  %d%%  %s",
                  gunName, gunAmmo, gunCap, gunPct,
                  snap.autoAim ? "autoAIM ON" : "autoAIM OFF");
    if (asmS) {
        std::snprintf(buf[1], sizeof buf[1], "反舰  %s  %d/%d  %d%%",
                      asmS->name, asmS->count, asmS->capacity,
                      ui::percentCeil(asmS->count, asmS->capacity));
    } else {
        std::snprintf(buf[1], sizeof buf[1], "反舰  --");
    }
    if (intS) {
        std::snprintf(buf[2], sizeof buf[2], "拦截  %s  %d/%d  %d%%",
                      intS->name, intS->count, intS->capacity,
                      ui::percentCeil(intS->count, intS->capacity));
    } else {
        std::snprintf(buf[2], sizeof buf[2], "拦截  --");
    }

    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const float x = static_cast<float>(mp.x) + DX;
    const float y = static_cast<float>(mp.y) + DY;
    for (int i = 0; i < 3; ++i) {
        m_lines[i].setCharacterSize(FONT);   // 重复值不会重排字形（见 TextRender 缓存）
        m_lines[i].setColor(COLOR);
        m_lines[i].setText(buf[i]);
        m_lines[i].setPosition({x, y + static_cast<float>(i) * LINE_H});
        m_lines[i].draw(window);
    }
}
