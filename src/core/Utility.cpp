#include "Utility.h"
#include <cmath>
#include <iostream>

class Player; // 前向声明，避免循环依赖

const sf::Font& getSharedFont() {
    static sf::Font font;
    static bool loaded = false;
    static bool attempted = false;

    if (!attempted) {
        attempted = true;
        // 微软雅黑（含中文）：.ttc 集合，FreeType 取 face 0 = "Microsoft YaHei"
        loaded = font.openFromFile("assets/msyh.ttc");
        if (!loaded) {
            std::cerr << "Failed to load font: msyh.ttc" << std::endl;
        }
    }
    return font;
}

sf::Vector2f getMovementInput() {
    sf::Vector2f input(0.f, 0.f);
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W)) input.y = -1.0f;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S)) input.y = 1.0f;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A)) input.x = -1.0f;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D)) input.x = 1.0f;

    float length = std::sqrt(input.x * input.x + input.y * input.y);
    if (length != 0.f) input /= length;
    return input;
}
bool isPaused() {
    static bool paused = false;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Escape)) {
        paused = !paused; // 切换状态
        // 等待按键释放，避免一次按下被多次检测到
        while (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Escape)) {
            sf::sleep(sf::milliseconds(100)); // 简单的去抖动处理
        }
    }
    return paused;
}