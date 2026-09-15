#include "LevelSelectPage.h"
#include "Utility.h"
#include "layout/DefaultLayout.h"
#include "layout/CommonLayout.h"        // 背景压暗
#include "layout/LevelSelectLayout.h"   // 本页简报布局/配色
#include "../levels/LevelDef.h"

using namespace HUDLayout;
using namespace LevelSelectLayout;

LevelSelectPage::LevelSelectPage()
{
    // 转盘项：关卡（顺序 = 关卡表）+ 末尾 "Return"。
    // lambda 只调用页面的 std::function 成员，回调由 Game 事后注入。
    const std::vector<Levels::LevelDef>& levels = Levels::allLevels();
    for (const Levels::LevelDef& lv : levels) {
        const int levelId = lv.id;   // 按值捕获 id（标识符，非下标/指针）
        m_radial.addItem(lv.name, [this, levelId]() {
            if (onSelectLevel) onSelectLevel(levelId);
        });
    }
    m_radial.addItem("Return", [this]() {
        if (onBack) onBack();
    });

    // 右侧简报
    briefTitle.setCharacterSize(FONT_SIZE_LARGE);
    briefTitle.setColor(BRIEF_TITLE);
    briefText.setCharacterSize(FONT_SIZE_NORMAL);
    briefText.setColor(BRIEF_BODY);

    // 半透明黑色背景（保证转盘可读）
    backgroundDim.setFillColor(CommonLayout::DIM);
}

void LevelSelectPage::setOnSelectLevel(std::function<void(int)> callback) {
    onSelectLevel = std::move(callback);
}

void LevelSelectPage::setOnBack(std::function<void()> callback) {
    onBack = std::move(callback);
}

void LevelSelectPage::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2u winSize = window.getSize();
    const float w = static_cast<float>(winSize.x);
    const float h = static_cast<float>(winSize.y);

    backgroundDim.setSize(sf::Vector2f(w, h));
    m_radial.layoutForWindow(window);

    // 右侧简报：标题 + 正文（正文左上角对齐，支持多行）
    const float bx = w * BRIEF_X_FRAC;
    const float by = h * BRIEF_Y_FRAC;
    briefTitle.setPosition(sf::Vector2f(bx, by));
    briefText.setPosition(sf::Vector2f(bx, by + BRIEF_BODY_GAP));
}

void LevelSelectPage::onEnter() {}
void LevelSelectPage::onExit()  {}

// ============================================================
// 预览
// ============================================================

const Levels::LevelDef* LevelSelectPage::previewLevel() const {
    const std::vector<Levels::LevelDef>& levels = Levels::allLevels();
    const int sel = m_radial.selected();
    if (sel >= 0 && sel < static_cast<int>(levels.size()))
        return &levels[sel];
    return nullptr;   // 选中 "Return" 项
}

// ============================================================
// 事件 / 每帧
// ============================================================

void LevelSelectPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_radial.handleEvent(event, window);
}

void LevelSelectPage::update(float deltaTime) {
    m_radial.update(deltaTime);
}

void LevelSelectPage::render(sf::RenderWindow& window) {
    window.draw(backgroundDim);
    m_radial.render(window);

    // 右侧简报（随转盘选中项刷新）
    if (const Levels::LevelDef* lv = previewLevel()) {
        briefTitle.setText(lv->name);
        briefText.setText(lv->briefing);
        briefTitle.draw(window);
        briefText.draw(window);
    }

    mouseCrosshair.drawAt(window, 1.f);
}
