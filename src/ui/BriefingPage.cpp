#include "BriefingPage.h"
#include "Utility.h"
#include "layout/DefaultLayout.h"
#include "../levels/LevelDef.h"

using namespace HUDLayout;

BriefingPage::BriefingPage(int levelId)
{
    // 标题
    titleText.setText("BRIEFING");
    titleText.setCharacterSize(FONT_SIZE_TITLE);
    titleText.setColor(sf::Color(220, 220, 255, 255));

    // 当前关卡：显示名取自关卡表（id 查不到时回退占位文字）
    const Levels::LevelDef* level = Levels::findLevel(levelId);
    levelText.setText(level ? level->name : "Unknown Level");
    levelText.setCharacterSize(FONT_SIZE_LARGE);
    levelText.setColor(sf::Color(200, 200, 200, 255));

    // 简报正文：取自关卡表（正文内 \n 即换行，sf::Text 原生支持）
    infoText.setText(level ? level->briefing : "No briefing data available.");
    infoText.setCharacterSize(FONT_SIZE_NORMAL);
    infoText.setColor(sf::Color(160, 160, 160, 220));

    // 进入游戏按钮
    startButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    startButton.setText("Launch");
    startButton.setColors(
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

void BriefingPage::setOnStart(std::function<void()> callback) {
    onStart = std::move(callback);
    startButton.setCallback([this]() {
        if (onStart) onStart();
    });
}

void BriefingPage::setOnBack(std::function<void()> callback) {
    onBack = std::move(callback);
    returnButton.setCallback([this]() {
        if (onBack) onBack();
    });
}

void BriefingPage::layoutForWindow(const sf::RenderWindow& window) {
    // 使用真实窗口尺寸（全窗 default view，UI 坐标 = 窗口像素）
    sf::Vector2u winSize = window.getSize();
    float cx = static_cast<float>(winSize.x) / 2.f;
    float cy = static_cast<float>(winSize.y) / 2.f;

    // 标题在窗口上半部分
    titleText.setCentered(sf::Vector2f(cx, cy + MENU_TITLE_DY));

    // 关卡文字（标题下方居中）
    levelText.setCentered(sf::Vector2f(cx, cy - 120.f));

    // 简报占位文字（居中）
    infoText.setCentered(sf::Vector2f(cx, cy - 30.f));

    // 背景覆盖全窗口
    backgroundDim.setSize(sf::Vector2f(static_cast<float>(winSize.x),
                                        static_cast<float>(winSize.y)));

    // 按钮垂直排列（间距 MENU_BTN_DY）
    const float bx = cx - MENU_BTN_W / 2.f;
    startButton.setPosition(sf::Vector2f(bx, cy + 40.f));
    returnButton.setPosition(sf::Vector2f(bx, cy + 40.f + MENU_BTN_DY));
}

void BriefingPage::onEnter() {}
void BriefingPage::onExit()  {}

void BriefingPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    startButton.handleEvent(event, window);
    returnButton.handleEvent(event, window);
}

void BriefingPage::update(float deltaTime) {
    (void)deltaTime;
}

void BriefingPage::render(sf::RenderWindow& window) {
    window.draw(backgroundDim);
    titleText.draw(window);
    levelText.draw(window);
    infoText.draw(window);
    startButton.render(window);
    returnButton.render(window);
    mouseCrosshair.drawAt(window, 1.f);
}
