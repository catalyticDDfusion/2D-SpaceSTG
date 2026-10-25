#include "CrosshairReadout.h"
#include "layout/DefaultLayout.h"
#include <cstdio>

void CrosshairReadout::draw(sf::RenderWindow& window, const TelemetrySnapshot& snap) {
    using namespace CrosshairReadoutLayout;

    // ── 主炮：取首门（与 AmmoSelectWidget 同源）的当前槽 ──
    const char* gunName = "--";
    int gunAmmo = 0, gunCap = 0, gunPct = 0;
    if (!snap.mainGuns.empty() && !snap.mainGuns.front().slots.empty()) {
        const auto& t = snap.mainGuns.front();
        int idx = t.currentSlot;
        if (idx < 0 || idx >= static_cast<int>(t.slots.size())) idx = 0;
        const auto& s = t.slots[idx];
        gunName = (s.name && s.name[0]) ? s.name : "--";
        gunAmmo = static_cast<int>(s.ammo);
        gunCap  = static_cast<int>(s.capacity);
        gunPct  = (s.capacity > 0.f) ? static_cast<int>(100.f * s.ammo / s.capacity) : 0;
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

    auto pct = [](int count, int cap) {
        return (cap > 0) ? (100 * count / cap) : 0;
    };

    char buf[3][192];
    std::snprintf(buf[0], sizeof buf[0], "主炮  %s  %d/%d  %d%%  %s",
                  gunName, gunAmmo, gunCap, gunPct,
                  snap.autoAim ? "autoAIM ON" : "autoAIM OFF");
    if (asmS) {
        std::snprintf(buf[1], sizeof buf[1], "反舰  %s  %d/%d  %d%%",
                      asmS->name, asmS->count, asmS->capacity,
                      pct(asmS->count, asmS->capacity));
    } else {
        std::snprintf(buf[1], sizeof buf[1], "反舰  --");
    }
    if (intS) {
        std::snprintf(buf[2], sizeof buf[2], "拦截  %s  %d/%d  %d%%",
                      intS->name, intS->count, intS->capacity,
                      pct(intS->count, intS->capacity));
    } else {
        std::snprintf(buf[2], sizeof buf[2], "拦截  --");
    }

    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const float x = static_cast<float>(mp.x) + DX;
    const float y = static_cast<float>(mp.y) + DY;
    for (int i = 0; i < 3; ++i) {
        if (!m_init) {
            m_lines[i].setCharacterSize(FONT);
            m_lines[i].setColor(COLOR);
        }
        m_lines[i].setText(buf[i]);
        m_lines[i].setPosition({x, y + static_cast<float>(i) * LINE_H});
        m_lines[i].draw(window);
    }
    m_init = true;
}
