#include "BriefingPage.h"
#include "UiTheme.h"
#include "layout/BriefingLayout.h"
#include "../levels/LevelDef.h"
#include <algorithm>
#include <cstdio>
#include <string>

using namespace BriefingLayout;

// ============================================================
// 构造
// ============================================================

BriefingPage::BriefingPage()
{
    m_backgroundDim.setFillColor(sf::Color(0, 0, 0, 176));

    m_label.setText("MISSION BRIEFING");
    m_label.setCharacterSize(LABEL_SIZE);
    m_label.setLetterSpacing(2.0f);
    m_label.setColor(UiTheme::paper(108));

    m_title.setCharacterSize(TITLE_SIZE);
    m_title.setLetterSpacing(1.04f);
    m_title.setColor(UiTheme::paper(240));

    m_body.setCharacterSize(BODY_SIZE);
    m_body.setLineSpacing(1.55f);
    m_body.setColor(UiTheme::paper(190));

    m_objLabel.setText("OBJECTIVES");
    m_objLabel.setCharacterSize(10);
    m_objLabel.setLetterSpacing(2.0f);
    m_objLabel.setColor(UiTheme::paper(100));
    for (TextRender& t : m_obj) {
        t.setCharacterSize(16);
        t.setLetterSpacing(1.05f);
        t.setColor(UiTheme::paper(178));
    }

    m_hint.setText("ESC   BACK          ENTER   CONTINUE");
    m_hint.setCharacterSize(11);
    m_hint.setLetterSpacing(1.4f);
    m_hint.setColor(UiTheme::paper(88));

    // 两个按钮：点击 → 走与键盘同一条回调路径（requestContinue / requestBack）
    m_continueButton.setText("Continue");
    m_continueButton.setSize(sf::Vector2f(BTN_W, BTN_H));
    m_continueButton.setGhost(true);
    m_continueButton.setCallback([this]() { requestContinue(); });

    m_backButton.setText("Back");
    m_backButton.setSize(sf::Vector2f(BTN_W, BTN_H));
    m_backButton.setGhost(true);
    m_backButton.setCallback([this]() { requestBack(); });
}

// ============================================================
// 回调 / 生命周期
// ============================================================

void BriefingPage::setOnContinue(std::function<void()> callback) {
    m_onContinue = std::move(callback);
}

void BriefingPage::setOnBack(std::function<void()> callback) {
    m_onBack = std::move(callback);
}

void BriefingPage::requestContinue() {
    if (m_onContinue) m_onContinue();
}

void BriefingPage::requestBack() {
    if (m_onBack) m_onBack();
}

void BriefingPage::onEnter() {
    refreshTitle();   // 每次进入按当前关卡刷新标题
}

void BriefingPage::onExit() {}

// 标题 = 关卡名；正文 = 简报（与选关页右栏同一数据源）
void BriefingPage::refreshTitle() {
    const Levels::LevelDef* lv = Levels::findLevel(m_levelId);
    m_title.setText(lv ? lv->name : "");
    m_body.setText((lv && lv->briefing) ? lv->briefing : "");
    m_objCount = lv ? std::min(static_cast<int>(lv->steps.size()), 5) : 0;
    for (int i = 0; i < m_objCount; ++i) {
        const char* raw = lv->steps[static_cast<std::size_t>(i)].text;
        std::string s = raw ? raw : "";
        for (char& c : s)
            if (c == '\n' || c == '\r') c = ' ';
        char num[8];
        std::snprintf(num, sizeof(num), "%02d  ", i + 1);
        m_obj[i].setText(std::string(num) + s);
    }
}

// ============================================================
// 布局
// ============================================================

void BriefingPage::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float w = ws.x;
    const float h = ws.y;

    m_backgroundDim.setSize(sf::Vector2f(w, h));

    const float cardW = std::min(CARD_W_MAX, w - CARD_MARGIN_X * 2.f);
    const float cardH = std::min(CARD_H_MAX, h - CARD_MARGIN_Y * 2.f);
    m_cardRect = sf::FloatRect({(w - cardW) * 0.5f, (h - cardH) * 0.5f}, {cardW, cardH});

    // ★ 先刷新文字、再定位：setLeftCentered 按当前文字包围盒算原点。
    refreshTitle();

    const float cx = m_cardRect.position.x;
    const float cy = m_cardRect.position.y;
    const float cw = m_cardRect.size.x;
    const float ch = m_cardRect.size.y;

    m_label.setLeftCentered({cx + CARD_PAD, cy + SECTION_DY});
    m_title.setLeftCentered({cx + CARD_PAD, cy + 92.f});
    m_body.setPosition({cx + CARD_PAD, cy + BODY_DY});
    m_objLabel.setLeftCentered({cx + CARD_PAD, cy + 272.f});
    for (int i = 0; i < 5; ++i)
        m_obj[i].setLeftCentered({cx + CARD_PAD, cy + 304.f + static_cast<float>(i) * 28.f});

    const float btnY = cy + ch - BTN_H - BTN_BOTTOM_PAD;
    m_backButton.setPosition({cx + CARD_PAD, btnY});
    m_continueButton.setPosition({cx + cw - CARD_PAD - BTN_W, btnY});
    m_hint.setLeftCentered({cx + CARD_PAD, cy + ch - 14.f});
}

// ============================================================
// 事件 / 每帧
// ============================================================

void BriefingPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_continueButton.handleEvent(event, window);
    m_backButton.handleEvent(event, window);
}

void BriefingPage::update(float deltaTime) {
    (void)deltaTime;
}

void BriefingPage::render(sf::RenderWindow& window) {
    window.draw(m_backgroundDim);

    const sf::FloatRect& r = m_cardRect;
    UiTheme::drawPanel(window, r, sf::Color(9, 10, 13, 250), UiTheme::paper(48), 1.f);
    UiTheme::drawVLine(window, r.position.x + 1.f, r.position.y, r.position.y + r.size.y,
                       UiTheme::paper(196), 2.f);

    m_label.draw(window);
    m_title.draw(window);
    UiTheme::drawHLine(window, r.position.x + CARD_PAD, r.position.x + r.size.x - CARD_PAD,
                       r.position.y + CARD_RULE_DY, UiTheme::paper(40), 1.f);
    m_body.draw(window);
    if (m_objCount > 0) {
        m_objLabel.draw(window);
        for (int i = 0; i < m_objCount; ++i) m_obj[i].draw(window);
    }

    m_backButton.render(window);
    m_continueButton.render(window);
    m_hint.draw(window);

    m_mouseCrosshair.drawAt(window, 1.f);
}
