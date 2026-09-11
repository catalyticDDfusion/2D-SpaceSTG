#include "LevelSelectPage.h"
#include "Utility.h"
#include "layout/DefaultLayout.h"

using namespace HUDLayout;

LevelSelectPage::LevelSelectPage()
{
    // 标题
    titleText.setText("SELECT LEVEL");
    titleText.setCharacterSize(FONT_SIZE_TITLE);
    titleText.setColor(sf::Color(220, 220, 255, 255));

    // 关卡 1 按钮
    level1Button.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    level1Button.setText("Level 01");
    level1Button.setColors(
        sf::Color(40, 80, 40, 200),
        sf::Color(60, 120, 60, 220),
        sf::Color(20, 40, 20, 240)
    );

    // 关卡 2 按钮
    level2Button.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    level2Button.setText("Level 02");
    level2Button.setColors(
        sf::Color(40, 80, 40, 200),
        sf::Color(60, 120, 60, 220),
        sf::Color(20, 40, 20, 240)
    );

    // 返回按钮
    returnButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    returnButton.setText("Return");
    returnButton.setColors(
        sf::Color(80, 40, 40, 200),
        sf::Color(140, 60, 60, 220),
        sf::Color(50, 20, 20, 240)
    );

    // 半透明黑色背景
    backgroundDim.setFillColor(sf::Color(0, 0, 0, 180));
}

void LevelSelectPage::setOnSelectLevel(std::function<void(int)> callback) {
    onSelectLevel = std::move(callback);
    level1Button.setCallback([this]() {
        if (onSelectLevel) onSelectLevel(1);
    });
    level2Button.setCallback([this]() {
        if (onSelectLevel) onSelectLevel(2);
    });
}

void LevelSelectPage::setOnBack(std::function<void()> callback) {
    onBack = std::move(callback);
    returnButton.setCallback([this]() {
        if (onBack) onBack();
    });
}

void LevelSelectPage::layoutForWindow(const sf::RenderWindow& window) {
    // 使用真实窗口尺寸（全窗 default view，UI 坐标 = 窗口像素）
    sf::Vector2u winSize = window.getSize();
    float cx = static_cast<float>(winSize.x) / 2.f;
    float cy = static_cast<float>(winSize.y) / 2.f;

    // 标题在窗口上半部分
    titleText.setCentered(sf::Vector2f(cx, cy + MENU_TITLE_DY));

    // 背景覆盖全窗口
    backgroundDim.setSize(sf::Vector2f(static_cast<float>(winSize.x),
                                        static_cast<float>(winSize.y)));

    // 按钮垂直排列（间距 MENU_BTN_DY）
    const float bx = cx - MENU_BTN_W / 2.f;
    level1Button.setPosition(sf::Vector2f(bx, cy - 135.f));
    level2Button.setPosition(sf::Vector2f(bx, cy - 60.f));
    returnButton.setPosition(sf::Vector2f(bx, cy + 120.f));
}

void LevelSelectPage::onEnter() {}
void LevelSelectPage::onExit()  {}

void LevelSelectPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    level1Button.handleEvent(event, window);
    level2Button.handleEvent(event, window);
    returnButton.handleEvent(event, window);
}

void LevelSelectPage::update(float deltaTime) {
    (void)deltaTime;
}

void LevelSelectPage::render(sf::RenderWindow& window) {
    window.draw(backgroundDim);
    titleText.draw(window);
    level1Button.render(window);
    level2Button.render(window);
    returnButton.render(window);
    mouseCrosshair.drawAt(window, 1.f);
}
