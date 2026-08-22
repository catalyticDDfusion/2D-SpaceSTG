#include "MainMenuPage.h"
#include "Utility.h"
#include "layout/DefaultLayout.h"

using namespace HUDLayout;

MainMenuPage::MainMenuPage()
    : titleText(getSharedFont())
{
    // 标题
    titleText.setString("SPACE STG");
    titleText.setCharacterSize(FONT_SIZE_TITLE);
    titleText.setFillColor(sf::Color(220, 220, 255, 255));
    // 居中（在 onEnter 中根据窗口大小调整位置）

    // 开始按钮
    startButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    startButton.setText("Start Game");
    startButton.setColors(
        sf::Color(40, 80, 40, 200),
        sf::Color(60, 120, 60, 220),
        sf::Color(20, 40, 20, 240)
    );

    // 编辑器按钮（点击后进入舰船编辑器）
    editorButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    editorButton.setText("Ship Editor");
    editorButton.setColors(
        sf::Color(30, 60, 90, 200),
        sf::Color(45, 90, 130, 220),
        sf::Color(18, 36, 55, 240)
    );

    // 设置按钮（预留，点击后回调由 Game 注入）
    settingsButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    settingsButton.setText("Settings");
    settingsButton.setColors(
        sf::Color(60, 60, 60, 200),
        sf::Color(100, 100, 100, 220),
        sf::Color(40, 40, 40, 240)
    );

    // 退出按钮
    exitButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    exitButton.setText("Exit");
    exitButton.setColors(
        sf::Color(80, 40, 40, 200),
        sf::Color(140, 60, 60, 220),
        sf::Color(50, 20, 20, 240)
    );

    // 半透明黑色背景
    backgroundDim.setFillColor(sf::Color(0, 0, 0, 180));
}

void MainMenuPage::onEnter() {
    // 布局由 Game 在构造时调用一次 layoutForWindow（或者在这里做）
    // 实际布局放在 render 前由 Game 调用 setLayout 完成
}

void MainMenuPage::onExit() {
    // 离开主菜单时的清理（暂无需求）
}

void MainMenuPage::setOnStartGame(std::function<void()> callback) {
    onStartGame = std::move(callback);
    startButton.setCallback([this]() {
        if (onStartGame) onStartGame();
    });
}

void MainMenuPage::setOnExitGame(std::function<void()> callback) {
    onExitGame = std::move(callback);
    exitButton.setCallback([this]() {
        if (onExitGame) onExitGame();
    });
}

void MainMenuPage::setOnSettings(std::function<void()> callback) {
    onSettings = std::move(callback);
    settingsButton.setCallback([this]() {
        if (onSettings) onSettings();
    });
}

void MainMenuPage::setOnEditor(std::function<void()> callback) {
    onEditor = std::move(callback);
    editorButton.setCallback([this]() {
        if (onEditor) onEditor();
    });
}

// 供 Game 调用，根据窗口大小布局元素
void MainMenuPage::layoutForWindow(const sf::RenderWindow& window) {
    // 使用真实窗口尺寸（全窗 default view，UI 坐标 = 窗口像素）
    sf::Vector2u winSize = window.getSize();
    float cx = static_cast<float>(winSize.x) / 2.f;
    float cy = static_cast<float>(winSize.y) / 2.f;

    // 标题在窗口上半部分
    sf::FloatRect tb = titleText.getLocalBounds();
    titleText.setOrigin(sf::Vector2f(tb.position.x + tb.size.x / 2.f,
                                      tb.position.y + tb.size.y / 2.f));
    titleText.setPosition(sf::Vector2f(cx, cy + MENU_TITLE_DY));

    // 背景覆盖全窗口
    backgroundDim.setSize(sf::Vector2f(static_cast<float>(winSize.x),
                                        static_cast<float>(winSize.y)));

    // 按钮垂直排列（间距 MENU_BTN_DY，自 MENU_FIRST_DY 起）
    const float bx = cx - MENU_BTN_W / 2.f;
    startButton.setPosition(sf::Vector2f(bx, cy + MENU_FIRST_DY));
    editorButton.setPosition(sf::Vector2f(bx, cy + MENU_FIRST_DY + MENU_BTN_DY));
    settingsButton.setPosition(sf::Vector2f(bx, cy + MENU_FIRST_DY + MENU_BTN_DY * 2.f));
    exitButton.setPosition(sf::Vector2f(bx, cy + MENU_FIRST_DY + MENU_BTN_DY * 3.f));
}

void MainMenuPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    startButton.handleEvent(event, window);
    editorButton.handleEvent(event, window);
    settingsButton.handleEvent(event, window);
    exitButton.handleEvent(event, window);
}

void MainMenuPage::update(float deltaTime) {
    // 主菜单无动态内容
    (void)deltaTime;
}

void MainMenuPage::render(sf::RenderWindow& window) {
    window.draw(backgroundDim);
    window.draw(titleText);
    startButton.render(window);
    editorButton.render(window);
    settingsButton.render(window);
    exitButton.render(window);
    mouseCrosshair.drawAt(window, 1.f);
}