#include "TerminalHud.h"
#include "../../core/Palette.h"
#include "../../core/Utility.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
namespace S = TerminalHudStyle;   // 命名空间别名（不能用 using = 给命名空间起别名）

sf::Color labelC()  { return Palette::alpha(Palette::BLUE, Palette::A_LABEL); }
sf::Color valueC()  { return Palette::alpha(Palette::BLUE, Palette::A_EMPH); }
sf::Color dimC()    { return Palette::alpha(Palette::BLUE, Palette::A_TRACE); }
sf::Color trackC()  { return Palette::alpha(Palette::BLUE, Palette::A_SURFACE); }
sf::Color lostC()   { return Palette::alpha(Palette::RED,  Palette::A_LABEL); }

const char* modeLabel(EngageMode m) {
    switch (m) {
    case EngageMode::Manual: return "MAN";
    case EngageMode::Off:    return "OFF";
    default:                 return "AUTO";
    }
}

// 读数：≤999 显示数值，否则显示百分比（3 位，满装 99%）
void formatCount(char* buf, std::size_t n, int rounds, int capacity) {
    if (capacity > 0 && rounds > 999) {
        int pct = static_cast<int>(100.0 * static_cast<double>(rounds) /
                                   static_cast<double>(capacity));
        std::snprintf(buf, n, "%3d%%", std::min(pct, 99));
    } else {
        std::snprintf(buf, n, "%4d", rounds);
    }
}
}  // namespace

TerminalHud::TerminalHud() {
    const sf::Font& font = getSharedFont();
    m_cellW = font.getGlyph(U'0', S::CHAR_SIZE, false).advance;

    const sf::Glyph& bracket = font.getGlyph(U'[', S::CHAR_SIZE, false);
    m_inkH  = bracket.bounds.size.y;
    m_barH  = m_inkH * S::BAR_HEIGHT_RATIO;

    // 字形的 setPosition 与墨迹顶之间差一个 ascent：量一次，条据此与括号对齐
    const std::string open = "[";
    sf::Text probe(font, sf::String::fromUtf8(open.begin(), open.end()), S::CHAR_SIZE);
    probe.setPosition({0.f, 0.f});
    m_inkTop = probe.getGlobalBounds().position.y;
}

void TerminalHud::setAnchor(sf::Vector2f bottomLeft) { m_anchor = bottomLeft; }

sf::Vector2f TerminalHud::screenOffset() const {
    return {m_anchor.x, m_anchor.y - m_height};   // 底对齐：内容长了往上长
}

void TerminalHud::clearLayout() {
    m_texts.clear();
    m_bars.clear();
    m_hits.clear();
    m_y = 0.f;
}

TerminalHud::TextItem& TerminalHud::addText(std::string text, float x, float y,
                                            unsigned size, sf::Color color,
                                            bool rightAlign) {
    TextItem it;
    it.text  = std::move(text);
    it.pos   = {x, y};
    it.size  = size;
    it.color = color;
    it.rightAlign = rightAlign;
    m_texts.push_back(std::move(it));
    return m_texts.back();
}

void TerminalHud::addBar(float x, float y, float w, float h, float fill, float queued,
                         float lost, bool dual, sf::Color fillC) {
    BarItem b;
    b.rect     = sf::FloatRect({x, y}, {w, h});
    b.fill     = std::clamp(fill, 0.f, 1.f);
    b.queued   = std::clamp(queued, 0.f, b.fill);
    b.lost     = std::clamp(lost, 0.f, 1.f - b.fill);
    b.dual     = dual;
    b.fillColor  = fillC;
    m_bars.push_back(b);
}

void TerminalHud::addHit(Hit::Kind kind, int a, int b, float x, float y, float w,
                         float h, bool enabled) {
    Hit hit;
    hit.kind    = kind;
    hit.a       = a;
    hit.b       = b;
    hit.rect    = sf::FloatRect({x, y}, {w, h});
    hit.enabled = enabled;
    m_hits.push_back(hit);
}

void TerminalHud::build(const TelemetrySnapshot& snap) {
    clearLayout();
    const float cell  = m_cellW;
    const float x0    = S::MARGIN_X;
    const float lineH = S::LINE_PITCH;

    auto colX = [&](int col) { return x0 + static_cast<float>(col) * cell; };
    auto barY = [&]() { return rowTop() + m_inkTop + (m_inkH - m_barH) * 0.5f; };

    // 条 + 两侧括号（同一套行内版式）
    auto drawBarRow = [&](float fill, float queued, float lost, bool dual,
                          sf::Color fillC, sf::Color frameC) {
        addText("[", colX(S::BAR_COL - 1), rowTop(), S::CHAR_SIZE, frameC);
        addText("]", colX(S::BAR_COL + S::BAR_CELLS), rowTop(), S::CHAR_SIZE, frameC);
        addBar(colX(S::BAR_COL), barY(), cell * static_cast<float>(S::BAR_CELLS), m_barH,
               fill, queued, lost, dual, fillC);
    };

    // 一段标题行 + 段尾三态按钮
    auto modeButtons = [&](WeaponGroup g) {
        const EngageMode cur = snap.weaponMode[weaponGroupIndex(g)];
        for (int m = 0; m < 3; ++m) {
            const auto em = static_cast<EngageMode>(m);
            const float bx = colX(S::MODE_COL + m * 6);
            addText(std::string("[") + modeLabel(em) + "]", bx, rowTop(), S::CHAR_SIZE,
                    em == cur ? valueC() : dimC());
            addHit(Hit::Kind::WeaponMode, static_cast<int>(g), m, bx, rowTop(),
                   6.f * cell, lineH, true);
        }
    };

    // ① 顶部两条全局模式
    const struct { WeaponGroup g; const char* name; } globals[] = {
        {WeaponGroup::Interceptor, "INTERCEPT"},
        {WeaponGroup::AntiShip,    "ANTI-SHIP"},
    };
    for (const auto& gm : globals) {
        addText(gm.name, colX(0), rowTop(), S::CHAR_SIZE, valueC());
        modeButtons(gm.g);
        nextRow();
    }

    // ② 斜发：组头（组尾开关）+ 每个发射架一行
    for (int g = 0; g < static_cast<int>(snap.railGroups.size()); ++g) {
        const auto& rg = snap.railGroups[static_cast<std::size_t>(g)];
        addText(std::string("斜发 ") + (rg.name ? rg.name : "--"), colX(0), rowTop(),
                S::CHAR_SIZE, valueC());
        const float bx = colX(S::STATUS_COL);
        addText(rg.enabled ? "[ON]" : "[OFF]", bx, rowTop(), S::CHAR_SIZE,
                rg.enabled ? valueC() : dimC());
        addHit(Hit::Kind::RailToggle, g, rg.enabled ? 1 : 0, bx, rowTop(), 4.f * cell,
               lineH, true);
        nextRow();

        int rowIdx = 0;
        for (const auto& r : snap.railLaunchers) {
            if (r.groupId != g) continue;
            ++rowIdx;

            char label[16];
            std::snprintf(label, sizeof(label), "L%d", rowIdx);
            addText(label, colX(1), rowTop(), S::CHAR_SIZE, labelC());

            char num[24];
            std::snprintf(num, sizeof(num), "%3d/%d", r.rounds, r.capacity);
            addText(num, colX(S::VALUE_COL), rowTop(), S::CHAR_SIZE, valueC(), true);

            const float fill = (r.capacity > 0)
                                   ? static_cast<float>(r.rounds) / static_cast<float>(r.capacity)
                                   : 0.f;
            const bool lost  = !r.alive;
            drawBarRow(fill, 0.f, lost ? 1.f : 0.f, false,
                       lost ? lostC() : labelC(), lost ? lostC() : labelC());

            const char* status = !r.alive    ? "LOST"
                               : r.reloading ? "RELOAD"
                               : (r.rounds <= 0) ? "EMPTY" : "READY";
            addText(status, colX(S::STATUS_COL), rowTop(), S::CHAR_SIZE,
                    (!r.alive || r.rounds <= 0) ? lostC() : labelC());
            nextRow();
        }
    }

    // ③ 弹药池：垂发 / 水平（点行 = 选优先弹种）
    auto poolSection = [&](const char* title,
                           const std::vector<TelemetrySnapshot::MissilePoolStatus>& pools,
                           Hit::Kind kind) {
        if (pools.empty()) return;
        addText(title, colX(0), rowTop(), S::CHAR_SIZE, dimC());
        nextRow();

        for (int i = 0; i < static_cast<int>(pools.size()); ++i) {
            const auto& p = pools[static_cast<std::size_t>(i)];
            addText(p.name && *p.name ? p.name : "--", colX(1), rowTop(), S::CHAR_SIZE,
                    labelC());

            char num[16];
            formatCount(num, sizeof(num), p.rounds, p.capacity);
            addText(num, colX(S::VALUE_COL), rowTop(), S::CHAR_SIZE, valueC(), true);

            const float cap  = static_cast<float>(std::max(1, p.capacity));
            const float fill = static_cast<float>(p.rounds) / cap;
            const float lost = static_cast<float>(p.destroyed) / cap;
            const float q    = static_cast<float>(p.queued) / cap;
            drawBarRow(fill, q, lost, false, labelC(), labelC());

            addHit(kind, i, 0, colX(0), rowTop(), cell * 20.f, lineH, true);
            m_hits.back().id = (p.id != nullptr) ? p.id : "";
            nextRow();
        }
    };
    poolSection("垂发", snap.vlsPools, Hit::Kind::VlsPool);
    poolSection("水平", snap.horizontalPools, Hit::Kind::HorizPool);

    // ④ 主炮：以首门炮的槽表为准（全舰统一切换）
    if (!snap.mainGuns.empty()) {
        const auto& t = snap.mainGuns.front();
        addText("主炮", colX(0), rowTop(), S::CHAR_SIZE, valueC());
        modeButtons(WeaponGroup::Gun);
        nextRow();

        for (int i = 0; i < static_cast<int>(t.slots.size()); ++i) {
            const auto& s = t.slots[static_cast<std::size_t>(i)];
            addText(s.name && *s.name ? s.name : "--", colX(1), rowTop(), S::CHAR_SIZE,
                    labelC());

            char num[16];
            formatCount(num, sizeof(num), static_cast<int>(s.ammo),
                        static_cast<int>(s.capacity));
            addText(num, colX(S::VALUE_COL), rowTop(), S::CHAR_SIZE, valueC(), true);

            const float cap  = (s.capacity > 0.f) ? s.capacity : 1.f;
            const float fill = s.ammo / cap;
            drawBarRow(fill, 0.f, t.alive ? 0.f : 1.f, true,
                       labelC(), labelC());
            addHit(Hit::Kind::GunRow, i, 0, colX(0), rowTop(), cell * 20.f, lineH, true);
            nextRow();
        }
    }

    // ⑤ 近防炮：逐门一行（模式为全组一个）
    if (!snap.ciwsGuns.empty()) {
        addText("近防", colX(0), rowTop(), S::CHAR_SIZE, valueC());
        modeButtons(WeaponGroup::Ciws);
        nextRow();

        for (int i = 0; i < static_cast<int>(snap.ciwsGuns.size()); ++i) {
            const auto& t = snap.ciwsGuns[static_cast<std::size_t>(i)];
            char label[16];
            std::snprintf(label, sizeof(label), "CIWS-%d", i + 1);
            addText(label, colX(1), rowTop(), S::CHAR_SIZE, labelC());

            const float ammo = t.slots.empty() ? 0.f : t.slots.front().ammo;
            const float cap  = t.slots.empty() ? 0.f : t.slots.front().capacity;
            char num[16];
            formatCount(num, sizeof(num), static_cast<int>(ammo), static_cast<int>(cap));
            addText(num, colX(S::VALUE_COL), rowTop(), S::CHAR_SIZE, valueC(), true);

            const float fill = (cap > 0.f) ? ammo / cap : 0.f;
            drawBarRow(fill, 0.f, t.alive ? 0.f : 1.f, false, labelC(), labelC());
            nextRow();
        }
    }

    m_height = m_y;
}

void TerminalHud::update(float /*dt*/, const TelemetrySnapshot& snap) { build(snap); }

void TerminalHud::drawBar(sf::RenderWindow& window, const BarItem& bar,
                          sf::Vector2f off) {
    const sf::Vector2f pos{bar.rect.position.x + off.x, bar.rect.position.y + off.y};
    const sf::Vector2f size = bar.rect.size;

    m_rect.setPosition(pos);
    m_rect.setSize(size);
    m_rect.setFillColor(trackC());
    window.draw(m_rect);

    if (bar.dual) {
        // 每格两根竖条（四等分：条/缝/条/缝）
        const int cells = static_cast<int>(std::floor(bar.fill * static_cast<float>(S::BAR_CELLS)));
        const float cw = m_cellW;
        for (int i = 0; i < cells; ++i) {
            for (int k = 0; k < 2; ++k) {
                m_rect.setPosition({pos.x + static_cast<float>(i) * cw + static_cast<float>(k) * cw * 0.5f,
                                    pos.y});
                m_rect.setSize({cw * 0.25f, size.y});
                m_rect.setFillColor(bar.fillColor);
                window.draw(m_rect);
            }
        }
        return;
    }

    if (bar.fill > 0.f) {
        m_rect.setPosition(pos);
        m_rect.setSize({size.x * bar.fill, size.y});
        m_rect.setFillColor(bar.fillColor);
        window.draw(m_rect);
    }
    if (bar.queued > 0.f) {
        const float w = size.x * bar.queued;
        m_rect.setPosition({pos.x + size.x * bar.fill - w, pos.y});
        m_rect.setSize({w, size.y});
        m_rect.setFillColor(valueC());
        window.draw(m_rect);
    }
    if (bar.lost > 0.f) {
        const float w = size.x * bar.lost;
        m_rect.setPosition({pos.x + size.x - w, pos.y});
        m_rect.setSize({w, size.y});
        m_rect.setFillColor(lostC());
        window.draw(m_rect);
    }
}

void TerminalHud::render(sf::RenderWindow& window) {
    const sf::Vector2f off = screenOffset();

    for (const auto& b : m_bars) drawBar(window, b, off);

    while (m_slots.size() < m_texts.size()) m_slots.emplace_back();

    for (std::size_t i = 0; i < m_texts.size(); ++i) {
        const TextItem& t = m_texts[i];
        TextRender& r = m_slots[i];
        r.setCharacterSize(t.size);
        r.setText(t.text);
        r.setColor(t.color);
        if (t.rightAlign) {
            const sf::FloatRect lb = r.getLocalBounds();
            r.setPosition({t.pos.x + off.x - lb.size.x, t.pos.y + off.y});
        } else {
            r.setPosition({t.pos.x + off.x, t.pos.y + off.y});
        }
        r.draw(window);
    }
}

bool TerminalHud::handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                              CommandQueue& out) {
    const sf::Vector2i pixel = sf::Mouse::getPosition(window);
    const sf::Vector2f mouse = window.mapPixelToCoords(pixel);
    const sf::Vector2f off   = screenOffset();

    int hit = -1;
    for (int i = 0; i < static_cast<int>(m_hits.size()); ++i) {
        const Hit& h = m_hits[static_cast<std::size_t>(i)];
        if (!h.enabled) continue;
        if (h.rect.contains({mouse.x - off.x, mouse.y - off.y})) { hit = i; break; }
    }

    const auto* mb = event.getIf<sf::Event::MouseButtonReleased>();
    if (!mb || mb->button != sf::Mouse::Button::Left || hit < 0) return false;

    const Hit& h = m_hits[static_cast<std::size_t>(hit)];
    switch (h.kind) {
    case Hit::Kind::WeaponMode:
        out.push2(UICommandType::SetWeaponMode, h.a, h.b);
        break;
    case Hit::Kind::RailToggle:
        out.push2(UICommandType::SetRailGroupEnabled, h.a, h.b != 0 ? 0 : 1);
        break;
    case Hit::Kind::VlsPool:
    case Hit::Kind::HorizPool:
        // 弹种选择：垂发/水平共用一个「按 C 发射的优先弹种」
        if (!h.id.empty())
            out.push(UICommandType::MissileSelectAmmo, 0, 0.f, h.id.c_str());
        break;
    case Hit::Kind::GunRow:
        out.push(UICommandType::GunSelectSlot, h.a);
        break;
    }
    return true;
}
