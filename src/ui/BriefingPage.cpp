#include "BriefingPage.h"
#include "layout/CommonLayout.h"        // 背景压暗 DIM
#include "layout/BriefingLayout.h"      // 本页排版常量
#include "layout/LevelSelectLayout.h"   // 关卡名颜色（与选关页右侧标题同色）
#include "../levels/LevelDef.h"         // Levels::findLevel / LevelDef::name

using namespace BriefingLayout;

// ============================================================
// 构造
// ============================================================

BriefingPage::BriefingPage()
{
    m_backgroundDim.setFillColor(CommonLayout::DIM);

    m_title.setCharacterSize(TITLE_SIZE);
    m_title.setColor(LevelSelectLayout::BRIEF_TITLE);

    // 两个按钮：点击 → 走与键盘同一条回调路径（requestContinue / requestBack）
    m_continueButton.setText("Continue");
    m_continueButton.setSize(sf::Vector2f(BTN_W, BTN_H));
    m_continueButton.setCallback([this]() { requestContinue(); });

    m_backButton.setText("Back");
    m_backButton.setSize(sf::Vector2f(BTN_W, BTN_H));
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

// 标题 = 关卡名（与选关页按钮文字共用 LevelDef::name）；id 无效则留空
void BriefingPage::refreshTitle() {
    const Levels::LevelDef* lv = Levels::findLevel(m_levelId);
    m_title.setText(lv ? lv->name : "");
}

// ============================================================
// 布局
// ============================================================

void BriefingPage::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2u ws = window.getSize();
    const float w = static_cast<float>(ws.x);
    const float h = static_cast<float>(ws.y);

    m_backgroundDim.setSize(sf::Vector2f(w, h));

    // ★ 先刷新标题文字、再做居中：setCentered 按【当前文字】的包围盒算原点。
    //   若顺序反过来（先居中、后设字，如 onEnter 里的 refreshTitle），首次进入
    //   标题会偏；只有下一次 layout（最大化 / 还原触发）才对齐 —— 此处修正该顺序。
    refreshTitle();
    m_title.setCentered(sf::Vector2f(w * 0.5f, h * TITLE_Y_FRAC));

    // 按钮：角标布局（与 Settings / Ship Editor 的 Back 同款数值）——
    //   Back 左下、Continue 右下，两者 y 相同、各贴一侧 50px。
    const float by = h - BTN_MARGIN_Y;
    m_backButton.setPosition(sf::Vector2f(BTN_MARGIN_X, by));
    m_continueButton.setPosition(sf::Vector2f(w - BTN_MARGIN_X - BTN_W, by));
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
    m_title.draw(window);
    m_continueButton.render(window);
    m_backButton.render(window);
    m_mouseCrosshair.drawAt(window, 1.f);
}
