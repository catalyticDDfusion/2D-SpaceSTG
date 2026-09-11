#include "EditorMenuPage.h"
#include "Utility.h"
#include "layout/DefaultLayout.h"

using namespace HUDLayout;

EditorMenuPage::EditorMenuPage()
{
    titleText.setText("EDITOR");
    titleText.setCharacterSize(FONT_SIZE_TITLE);
    titleText.setColor(sf::Color(220, 220, 255, 255));

    // 舰船编辑器（装甲 + 挂载）
    shipButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    shipButton.setText("Ship Editor");
    shipButton.setColors(
        sf::Color(30, 60, 90, 200),
        sf::Color(45, 90, 130, 220),
        sf::Color(18, 36, 55, 240)
    );

    // 模块编辑器（data/modules 定义）
    moduleButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    moduleButton.setText("Module Editor");
    moduleButton.setColors(
        sf::Color(40, 70, 50, 200),
        sf::Color(60, 110, 75, 220),
        sf::Color(20, 40, 28, 240)
    );

    // 返回主页
    returnButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    returnButton.setText("Return");
    returnButton.setColors(
        sf::Color(80, 40, 40, 200),
        sf::Color(140, 60, 60, 220),
        sf::Color(50, 20, 20, 240)
    );

    backgroundDim.setFillColor(sf::Color(0, 0, 0, 180));
}

void EditorMenuPage::setOnShip(std::function<void()> callback) {
    onShip = std::move(callback);
    shipButton.setCallback([this]() {
        if (onShip) onShip();
    });
}

void EditorMenuPage::setOnModule(std::function<void()> callback) {
    onModule = std::move(callback);
    moduleButton.setCallback([this]() {
        if (onModule) onModule();
    });
}

void EditorMenuPage::setOnBack(std::function<void()> callback) {
    onBack = std::move(callback);
    returnButton.setCallback([this]() {
        if (onBack) onBack();
    });
}

void EditorMenuPage::layoutForWindow(const sf::RenderWindow& window) {
    sf::Vector2u winSize = window.getSize();
    float cx = static_cast<float>(winSize.x) / 2.f;
    float cy = static_cast<float>(winSize.y) / 2.f;

    titleText.setCentered(sf::Vector2f(cx, cy + MENU_TITLE_DY));

    backgroundDim.setSize(sf::Vector2f(static_cast<float>(winSize.x),
                                       static_cast<float>(winSize.y)));

    const float bx = cx - MENU_BTN_W / 2.f;
    shipButton.setPosition(sf::Vector2f(bx, cy + MENU_FIRST_DY));
    moduleButton.setPosition(sf::Vector2f(bx, cy + MENU_FIRST_DY + MENU_BTN_DY));
    returnButton.setPosition(sf::Vector2f(bx, cy + MENU_FIRST_DY + MENU_BTN_DY * 2.f));
}

void EditorMenuPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    shipButton.handleEvent(event, window);
    moduleButton.handleEvent(event, window);
    returnButton.handleEvent(event, window);
}

void EditorMenuPage::update(float deltaTime) {
    (void)deltaTime;
}

void EditorMenuPage::render(sf::RenderWindow& window) {
    window.draw(backgroundDim);
    titleText.draw(window);
    shipButton.render(window);
    moduleButton.render(window);
    returnButton.render(window);
    mouseCrosshair.drawAt(window, 1.f);
}

void EditorMenuPage::onEnter() {
}

void EditorMenuPage::onExit() {
}
