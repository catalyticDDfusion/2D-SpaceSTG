#include "PausePage.h"
#include "Utility.h"
#include "../world/aimBox.h"

PausePage::PausePage()
    : pauseLabel(getSharedFont())
{
    // 半透明深色遮罩
    overlay.setFillColor(sf::Color(0, 0, 0, 150));

    // "PAUSED" 标题
    pauseLabel.setString("PAUSED");
    pauseLabel.setCharacterSize(48);
    pauseLabel.setFillColor(sf::Color(255, 255, 255, 200));

    // 继续按钮
    resumeButton.setSize(sf::Vector2f(280.f, 60.f));
    resumeButton.setText("Resume");
    resumeButton.setColors(
        sf::Color(40, 80, 40, 200),
        sf::Color(60, 120, 60, 220),
        sf::Color(20, 40, 20, 240)
    );

    // 返回主菜单按钮
    returnButton.setSize(sf::Vector2f(280.f, 60.f));
    returnButton.setText("Return to Menu");
    returnButton.setColors(
        sf::Color(80, 40, 40, 200),
        sf::Color(140, 60, 60, 220),
        sf::Color(50, 20, 20, 240)
    );
}

void PausePage::setOnResume(std::function<void()> callback) {
    onResume = std::move(callback);
    resumeButton.setCallback([this]() {
        if (onResume) onResume();
    });
}

void PausePage::setOnReturnToMenu(std::function<void()> callback) {
    onReturnToMenu = std::move(callback);
    returnButton.setCallback([this]() {
        if (onReturnToMenu) onReturnToMenu();
    });
}

void PausePage::layoutForWindow(const sf::RenderWindow& window) {
    // 固定逻辑分辨率
    sf::Vector2u winSize(1600, 1200);
    float cx = static_cast<float>(winSize.x) / 2.f;
    float cy = static_cast<float>(winSize.y) / 2.f;

    // 遮罩铺满全屏
    overlay.setSize(sf::Vector2f(static_cast<float>(winSize.x),
                                  static_cast<float>(winSize.y)));

    // "PAUSED" 标题居中偏上
    sf::FloatRect tb = pauseLabel.getLocalBounds();
    pauseLabel.setOrigin(sf::Vector2f(tb.position.x + tb.size.x / 2.f,
                                       tb.position.y + tb.size.y / 2.f));
    pauseLabel.setPosition(sf::Vector2f(cx, cy - 120.f));

    // 按钮居中排列
    resumeButton.setPosition(sf::Vector2f(cx - 140.f, cy - 30.f));
    returnButton.setPosition(sf::Vector2f(cx - 140.f, cy + 60.f));
}

void PausePage::onEnter() {}
void PausePage::onExit()  {}

void PausePage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    resumeButton.handleEvent(event, window);
    returnButton.handleEvent(event, window);
}

void PausePage::update(float deltaTime) {
    (void)deltaTime;
}

void PausePage::render(sf::RenderWindow& window) {
    window.draw(overlay);
    window.draw(pauseLabel);
    resumeButton.render(window);
    returnButton.render(window);
    mouseCrosshair.drawAt(window, 1.f);
}