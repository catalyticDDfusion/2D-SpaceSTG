#include "LevelEndPanel.h"
#include "UiTheme.h"
#include "layout/DefaultLayout.h"
#include "layout/LevelEndLayout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace LevelEndLayout;

namespace {
std::string pairText(int alive, int total) {
    return std::to_string(alive) + " / " + std::to_string(total);
}
} // namespace

LevelEndPanel::LevelEndPanel() {
    m_overlay.setFillColor(sf::Color(0, 0, 0, 0));

    m_title.setCharacterSize(TITLE_SIZE);
    m_title.setLetterSpacing(1.06f);

    m_status.setText("RESULT");
    m_status.setCharacterSize(LABEL_SIZE);
    m_status.setLetterSpacing(2.0f);
    m_status.setColor(UiTheme::paper(100));

    m_time.setCharacterSize(TIME_SIZE);
    m_time.setLetterSpacing(1.3f);
    m_time.setColor(UiTheme::paper(150));

    for (int s = 0; s < 2; ++s) {
        m_colTitle[s].setCharacterSize(COL_SIZE);
        m_colTitle[s].setLetterSpacing(2.0f);
        m_colTitle[s].setColor(s == 0 ? UiTheme::paper(164) : UiTheme::danger(196));
        m_colTitle[s].setText(s == 0 ? "PLAYER" : "ENEMY");
        for (int r = 0; r < 4; ++r) {
            m_rowValue[s][r].setCharacterSize(ROW_SIZE);
            m_rowValue[s][r].setLetterSpacing(1.0f);
            m_rowValue[s][r].setColor(s == 0 ? UiTheme::paper(232) : UiTheme::danger(214));
        }
    }

    static const char* const kLabels[4] = {"PLATES", "MODULES", "ROUNDS", "MISSILES"};
    for (int r = 0; r < 4; ++r) {
        m_rowLabel[r].setText(kLabels[r]);
        m_rowLabel[r].setCharacterSize(ROW_SIZE);
        m_rowLabel[r].setLetterSpacing(1.25f);
        m_rowLabel[r].setColor(UiTheme::paper(112));
    }

    m_menu.addItem("RETURN TO MENU", [this]() {
        if (m_onReturnToMenu) m_onReturnToMenu();
    });
    m_menu.setTextSizes(22, 11);
    m_menu.setShowIndex(false);
}

void LevelEndPanel::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float w = ws.x;
    const float h = ws.y;

    m_overlay.setSize({w, h});
    m_overlay.setPosition({0.f, 0.f});

    const float cardW = std::min(CARD_W_MAX, w - CARD_MARGIN_X * 2.f);
    const float cardH = std::min(CARD_H_MAX, h - CARD_MARGIN_Y * 2.f);
    m_cardRect = sf::FloatRect({(w - cardW) * 0.5f, (h - cardH) * 0.5f}, {cardW, cardH});

    const float cx = m_cardRect.position.x;
    const float cy = m_cardRect.position.y;

    m_status.setLeftCentered({cx + CARD_PAD, cy + STATUS_DY});
    m_title.setLeftCentered({cx + CARD_PAD, cy + TITLE_DY});
    m_timeRight = cx + cardW - CARD_PAD;
    m_valRight[0] = cx + cardW * 0.62f;
    m_valRight[1] = m_timeRight;

    for (int s = 0; s < 2; ++s) {
        const float titleW = m_colTitle[s].getLocalBounds().size.x;
        m_colTitle[s].setLeftCentered({m_valRight[s] - titleW, cy + COL_DY});
    }
    for (int r = 0; r < 4; ++r) {
        const float rowY = cy + ROW0_DY + static_cast<float>(r) * ROW_H;
        m_rowLabel[r].setLeftCentered({cx + CARD_PAD, rowY});
    }

    m_menu.setGeometry({cx + CARD_PAD, cy + MENU_DY}, cardW - CARD_PAD * 2.f, MENU_ROW_H);
}

void LevelEndPanel::show(const Levels::LevelResult& result, bool playerLost) {
    m_active = true;
    m_introT = 0.f;
    m_win = !playerLost;

    m_title.setText(playerLost ? "MISSION FAILED" : "LEVEL COMPLETE");
    m_title.setColor(playerLost ? UiTheme::danger(236) : UiTheme::paper(240));
    m_status.setColor(playerLost ? UiTheme::danger(158) : UiTheme::paper(108));

    fillStats(result);

    char buf[48];
    const int tenths = static_cast<int>(result.elapsed_s * 10.f + 0.5f);
    std::snprintf(buf, sizeof(buf), "TIME   %02d:%02d.%d", tenths / 600, (tenths / 10) % 60,
                  tenths % 10);
    m_time.setText(buf);

    m_menu.setSelected(0);
    m_menu.update(0.f);
}

void LevelEndPanel::fillStats(const Levels::LevelResult& result) {
    const std::string values[2][4] = {
        {
            pairText(result.player.plates.alive, result.player.plates.total),
            pairText(result.player.modules.aliveAll(), result.player.modules.totalAll()),
            std::to_string(result.player.roundsFired),
            std::to_string(result.player.missilesLaunched),
        },
        {
            pairText(result.enemy.plates.alive, result.enemy.plates.total),
            pairText(result.enemy.modules.aliveAll(), result.enemy.modules.totalAll()),
            std::to_string(result.enemy.roundsFired),
            std::to_string(result.enemy.missilesLaunched),
        },
    };
    for (int s = 0; s < 2; ++s)
        for (int r = 0; r < 4; ++r) m_rowValue[s][r].setText(values[s][r]);
}

void LevelEndPanel::update(float dt) {
    if (!m_active) return;
    if (m_introT < 1.f) m_introT = std::min(1.f, m_introT + dt / INTRO_SECONDS);
    m_menu.update(dt);
}

void LevelEndPanel::drawCard(sf::RenderWindow& window) {
    const sf::FloatRect& r = m_cardRect;
    UiTheme::drawPanel(window, r, sf::Color(9, 10, 13, 242), UiTheme::paper(58), 1.f);
    UiTheme::drawVLine(window, r.position.x + 1.f, r.position.y, r.position.y + r.size.y,
                       m_win ? UiTheme::paper(210) : UiTheme::danger(210), 2.f);

    m_status.draw(window);
    m_title.draw(window);
    m_time.setLeftCentered({m_timeRight - m_time.getLocalBounds().size.x,
                            r.position.y + TIME_DY});
    m_time.draw(window);

    UiTheme::drawHLine(window, r.position.x + CARD_PAD, r.position.x + r.size.x - CARD_PAD,
                       r.position.y + RULE_DY, UiTheme::paper(40), 1.f);
    UiTheme::drawHLine(window, r.position.x + CARD_PAD, r.position.x + r.size.x - CARD_PAD,
                       r.position.y + COL_RULE_DY, UiTheme::paper(28), 1.f);

    for (int s = 0; s < 2; ++s) {
        m_colTitle[s].draw(window);
        for (int r2 = 0; r2 < 4; ++r2) {
            const float rowY = r.position.y + ROW0_DY + static_cast<float>(r2) * ROW_H;
            m_rowValue[s][r2].setLeftCentered(
                {m_valRight[s] - m_rowValue[s][r2].getLocalBounds().size.x, rowY});
            m_rowValue[s][r2].draw(window);
        }
    }
    for (int r2 = 0; r2 < 4; ++r2) {
        const float rowY = r.position.y + ROW0_DY + static_cast<float>(r2) * ROW_H;
        m_rowLabel[r2].draw(window);
        UiTheme::drawHLine(window, r.position.x + CARD_PAD, r.position.x + r.size.x - CARD_PAD,
                           rowY + ROW_H * 0.5f, UiTheme::paper(18), 1.f);
    }

    UiTheme::drawHLine(window, r.position.x + CARD_PAD, r.position.x + r.size.x - CARD_PAD,
                       r.position.y + MENU_DY - 20.f, UiTheme::paper(30), 1.f);
    m_menu.render(window);
}

void LevelEndPanel::render(sf::RenderWindow& window) {
    if (!m_active) return;

    const float in = 1.f - std::pow(1.f - m_introT, 3.f);   // easeOutCubic
    m_overlay.setFillColor(sf::Color(0, 0, 0, static_cast<std::uint8_t>(214.f * in)));
    window.draw(m_overlay);

    const float slip = (1.f - in) * INTRO_SLIDE_PX;
    sf::View shifted = window.getView();
    shifted.move({0.f, slip});

    const sf::View saved = window.getView();
    window.setView(shifted);
    drawCard(window);
    window.setView(saved);
}

void LevelEndPanel::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    if (!m_active) return;
    if (m_introT < 0.9f) return;   // 入场期间不响应，避免命中区错位
    m_menu.handleEvent(event, window);
}
