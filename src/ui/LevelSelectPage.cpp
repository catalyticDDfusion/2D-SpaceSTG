#include "LevelSelectPage.h"
#include "UiTheme.h"
#include "layout/LevelSelectLayout.h"
#include "../levels/LevelDef.h"
#include <algorithm>
#include <cstdio>

using namespace LevelSelectLayout;

namespace {
// 卡片四角的内嵌 L 角标（比整圈边框更轻，像一张贴在图板上的纸）
void drawCardCorners(sf::RenderWindow& window, const sf::FloatRect& r, float len,
                     sf::Color color) {
    const float x0 = r.position.x, y0 = r.position.y;
    const float x1 = x0 + r.size.x, y1 = y0 + r.size.y;
    UiTheme::drawHLine(window, x0, x0 + len, y0, color, 1.f);
    UiTheme::drawVLine(window, x0, y0, y0 + len, color, 1.f);
    UiTheme::drawHLine(window, x1 - len, x1, y0, color, 1.f);
    UiTheme::drawVLine(window, x1, y0, y0 + len, color, 1.f);
    UiTheme::drawHLine(window, x0, x0 + len, y1, color, 1.f);
    UiTheme::drawVLine(window, x0, y1 - len, y1, color, 1.f);
    UiTheme::drawHLine(window, x1 - len, x1, y1, color, 1.f);
    UiTheme::drawVLine(window, x1, y1 - len, y1, color, 1.f);
}
} // namespace

LevelSelectPage::LevelSelectPage() {
    const std::vector<Levels::LevelDef>& levels = Levels::allLevels();
    for (const Levels::LevelDef& lv : levels) {
        const int levelId = lv.id;   // 按值捕获 id（标识符，非下标/指针）
        m_menu.addItem(lv.name, [this, levelId]() {
            if (onSelectLevel) onSelectLevel(levelId);
        });
    }
    m_menu.addItem("RETURN", [this]() {
        if (onBack) onBack();
    });
    m_menu.setTextSizes(30, 12);

    m_header.setText("SELECT MISSION");
    m_header.setCharacterSize(HEAD_SIZE);
    m_header.setLetterSpacing(1.05f);
    m_header.setColor(UiTheme::paper(240));

    m_subtitle.setText("TACTICAL COMMAND  /  OPERATION DECK");
    m_subtitle.setCharacterSize(12);
    m_subtitle.setLetterSpacing(1.8f);
    m_subtitle.setColor(UiTheme::paper(108));

    m_listLabel.setText("MISSIONS");
    m_listLabel.setCharacterSize(10);
    m_listLabel.setLetterSpacing(2.1f);
    m_listLabel.setColor(UiTheme::paper(88));

    m_hint.setText("↑ ↓   SELECT          ENTER   OPEN          ESC   BACK");
    m_hint.setCharacterSize(12);
    m_hint.setLetterSpacing(1.25f);
    m_hint.setColor(UiTheme::paper(92));

    m_cardLabel.setText("MISSION FILE");
    m_cardLabel.setCharacterSize(CARD_LABEL_SIZE);
    m_cardLabel.setLetterSpacing(2.0f);
    m_cardLabel.setColor(UiTheme::paper(105));

    m_cardIndex.setCharacterSize(CARD_INDEX_SIZE);
    m_cardIndex.setLetterSpacing(0.98f);
    m_cardIndex.setColor(UiTheme::paper(26));

    m_cardName.setCharacterSize(CARD_NAME_SIZE);
    m_cardName.setLetterSpacing(1.03f);
    m_cardName.setColor(UiTheme::paper(236));

    m_cardBody.setCharacterSize(CARD_BODY_SIZE);
    m_cardBody.setLineSpacing(1.55f);
    m_cardBody.setColor(UiTheme::paper(188));

    m_cardFoot.setCharacterSize(CARD_FOOT_SIZE);
    m_cardFoot.setLetterSpacing(1.5f);
    m_cardFoot.setColor(UiTheme::paper(120));

    m_objLabel.setText("OBJECTIVES");
    m_objLabel.setCharacterSize(10);
    m_objLabel.setLetterSpacing(2.0f);
    m_objLabel.setColor(UiTheme::paper(100));
    for (TextRender& t : m_obj) {
        t.setCharacterSize(16);
        t.setLetterSpacing(1.05f);
        t.setColor(UiTheme::paper(176));
    }

    m_depLabel.setText("DEPLOYMENT");
    m_depLabel.setCharacterSize(10);
    m_depLabel.setLetterSpacing(2.0f);
    m_depLabel.setColor(UiTheme::paper(100));
    for (int i = 0; i < 2; ++i) {
        m_depKey[i].setCharacterSize(15);
        m_depKey[i].setLetterSpacing(1.4f);
        m_depKey[i].setColor(UiTheme::paper(110));
        m_depVal[i].setCharacterSize(15);
        m_depVal[i].setLetterSpacing(1.1f);
        m_depVal[i].setColor(UiTheme::paper(196));
    }
    m_depKey[0].setText("PLAYER");
    m_depKey[1].setText("HOSTILES");
}

namespace {
// 步骤文字可能自带换行（操作说明），一行条目里把换行压成空格，并按码点截断。
std::string oneLine(const char* s) {
    std::string out = s ? s : "";
    for (char& c : out)
        if (c == '\n' || c == '\r') c = ' ';

    constexpr int kMaxCp = 42;
    int cp = 0;
    std::size_t cut = out.size();
    for (std::size_t i = 0; i < out.size(); ++i) {
        if ((static_cast<unsigned char>(out[i]) & 0xC0) != 0x80) {
            if (cp == kMaxCp) { cut = i; break; }
            ++cp;
        }
    }
    if (cut < out.size()) out = out.substr(0, cut) + "…";
    return out;
}
} // namespace

void LevelSelectPage::setOnSelectLevel(std::function<void(int)> callback) {
    onSelectLevel = std::move(callback);
}

void LevelSelectPage::setOnBack(std::function<void()> callback) {
    onBack = std::move(callback);
}

void LevelSelectPage::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float w = ws.x;
    const float h = ws.y;

    const float headY = h * HEAD_Y_FRAC;
    m_header.setLeftCentered({HEAD_X, headY});
    m_subtitle.setLeftCentered({HEAD_X + 2.f, headY + SUB_DY});
    m_listLabel.setLeftCentered({HEAD_X + 2.f, h * LIST_Y_FRAC - 46.f});
    m_hint.setLeftCentered({HEAD_X + 2.f, h - HINT_DY});

    const float listX = w * LIST_X_FRAC;
    const float listY = h * LIST_Y_FRAC;
    m_menu.setGeometry({listX, listY - ROW_H * 0.5f}, LIST_W, ROW_H);

    // 任务档案卡：右栏，宽高都留出边距
    const float cardX = std::max(w * CARD_X_FRAC, listX + LIST_W + 96.f);
    const float cardW = std::min(CARD_W_MAX, w - cardX - CARD_RIGHT_MARGIN);
    const float cardY = h * CARD_Y_FRAC;
    const float cardH = std::max(360.f, h * CARD_H_FRAC);
    m_cardRect = sf::FloatRect({cardX, cardY}, {cardW, std::max(cardW * 0.72f, cardH)});

    const float cx = m_cardRect.position.x;
    const float cy = m_cardRect.position.y;
    const float cw = m_cardRect.size.x;
    const float ch = m_cardRect.size.y;

    m_cardLabel.setLeftCentered({cx + CARD_PAD, cy + 36.f});
    m_cardName.setLeftCentered({cx + CARD_PAD, cy + 104.f});
    m_cardBody.setPosition({cx + CARD_PAD, cy + 168.f});
    m_cardFoot.setLeftCentered({cx + CARD_PAD, cy + ch - 38.f});
    m_cardIndex.setCentered({cx + cw - 92.f, cy + 92.f});

    m_objLabel.setLeftCentered({cx + CARD_PAD, cy + 300.f});
    for (int i = 0; i < 5; ++i)
        m_obj[i].setLeftCentered({cx + CARD_PAD, cy + 334.f + static_cast<float>(i) * 30.f});

    m_depLabel.setLeftCentered({cx + CARD_PAD, cy + 506.f});
    for (int i = 0; i < 2; ++i) {
        m_depKey[i].setLeftCentered({cx + CARD_PAD, cy + 540.f + static_cast<float>(i) * 28.f});
        m_depVal[i].setLeftCentered({cx + CARD_PAD + 130.f,
                                     cy + 540.f + static_cast<float>(i) * 28.f});
    }
}

void LevelSelectPage::onEnter() {}
void LevelSelectPage::onExit()  {}

const Levels::LevelDef* LevelSelectPage::previewLevel() const {
    const std::vector<Levels::LevelDef>& levels = Levels::allLevels();
    const int sel = m_menu.selected();
    if (sel >= 0 && sel < static_cast<int>(levels.size()))
        return &levels[static_cast<std::size_t>(sel)];
    return nullptr;   // 选中 "Return"
}

void LevelSelectPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_menu.handleEvent(event, window);
}

void LevelSelectPage::update(float deltaTime) {
    m_menu.update(deltaTime);
}

void LevelSelectPage::drawCard(sf::RenderWindow& window) {
    const sf::FloatRect r = m_cardRect;
    UiTheme::drawPanel(window, r, sf::Color(9, 10, 13, 176), UiTheme::paper(44), 1.f);
    UiTheme::drawVLine(window, r.position.x + 1.f, r.position.y, r.position.y + r.size.y,
                       UiTheme::paper(190), 2.f);
    drawCardCorners(window, r, 22.f, UiTheme::paper(72));

    const Levels::LevelDef* lv = previewLevel();
    int objCount = 0;
    if (lv) {
        m_cardLabel.setText("MISSION FILE");
        char idx[8];
        std::snprintf(idx, sizeof(idx), "%02d", lv->id);
        m_cardIndex.setText(idx);
        m_cardName.setText(lv->name);
        m_cardBody.setText(lv->briefing ? lv->briefing : "");
        m_cardFoot.setText("ENTER   DEPLOY          ESC   BACK");

        objCount = std::min(static_cast<int>(lv->steps.size()), 5);
        for (int i = 0; i < objCount; ++i) {
            char num[8];
            std::snprintf(num, sizeof(num), "%02d  ", i + 1);
            m_obj[i].setText(std::string(num) + oneLine(lv->steps[static_cast<std::size_t>(i)].text));
        }

        char hostiles[64];
        std::snprintf(hostiles, sizeof(hostiles), "%d   /   FLEETS %d",
                      static_cast<int>(lv->enemies.size()),
                      static_cast<int>(lv->fleets.size()));
        m_depVal[0].setText(lv->player.shipFile ? lv->player.shipFile : "--");
        m_depVal[1].setText(hostiles);
    } else {
        m_cardLabel.setText("NAVIGATION");
        m_cardIndex.setText("--");
        m_cardName.setText("Return to Main Menu");
        m_cardBody.setText("离开任务选择，回到主菜单。");
        m_cardFoot.setText("ENTER   RETURN          ESC   BACK");
    }

    m_cardLabel.draw(window);
    m_cardIndex.draw(window);
    m_cardName.draw(window);
    m_cardBody.draw(window);
    if (objCount > 0) {
        m_objLabel.draw(window);
        for (int i = 0; i < objCount; ++i) m_obj[i].draw(window);
    }
    if (lv) {
        m_depLabel.draw(window);
        for (int i = 0; i < 2; ++i) {
            m_depKey[i].draw(window);
            m_depVal[i].draw(window);
        }
    }
    m_cardFoot.draw(window);
}

void LevelSelectPage::render(sf::RenderWindow& window) {
    UiTheme::drawBackdrop(window, true);

    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float w = ws.x;
    const float h = ws.y;

    m_header.draw(window);
    m_subtitle.draw(window);
    UiTheme::drawHLine(window, HEAD_X, HEAD_X + RULE_W,
                       h * HEAD_Y_FRAC + RULE_DY, UiTheme::paper(42), 1.f);

    // 左侧列表与右栏之间的竖向发丝线
    const float dividerX = std::max(w * CARD_X_FRAC, HEAD_X + LIST_W + 96.f) - 56.f;
    UiTheme::drawVLine(window, dividerX, UiTheme::MARGIN_Y, h - UiTheme::MARGIN_Y,
                       UiTheme::paper(18), 1.f);

    m_listLabel.draw(window);
    m_menu.render(window);
    m_hint.draw(window);

    UiTheme::drawCornerMarksIn(window, ws, 28.f, 22.f, UiTheme::paper(42), 1.f);

    drawCard(window);

    mouseCrosshair.drawAt(window, 1.f);
}
