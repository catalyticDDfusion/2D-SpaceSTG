#include <SFML/Graphics.hpp>
#include <SFML/Window.hpp>
#include <cstdlib>
#include <ctime>
#include "Game.h"
#include "world/music.h"

// ==== [TEST] 分配控制台查看 printf 输出 发布前删除 ====
#ifdef _WIN32
#include <windows.h>
#include <cstdio>
#endif
// ==== [TEST END] ====

int main() {
    // ==== [TEST] ====
#ifdef _WIN32
    AllocConsole();
    FILE* fp;
    freopen_s(&fp, "CONOUT$", "w", stdout);
    freopen_s(&fp, "CONOUT$", "w", stderr);
#endif
    // ==== [TEST END] ====

    // 初始化随机数种子
    std::srand(static_cast<unsigned>(std::time(nullptr)));

    // 预载音效
    SoundEffectPlayer& sfx = SoundEffectPlayer::getInstance();
    sfx.loadSound("shoot",  "assets/shoot.ogg");
    sfx.loadSound("hit",    "assets/hit.ogg");
    sfx.loadSound("launch", "assets/launch.ogg");
    sfx.loadSound("ciws",   "assets/ciws.ogg");
    sfx.loadSound("nuke",   "assets/nuke.ogg");
    sfx.loadSound("thrust", "assets/thrust.ogg");

    sf::RenderWindow window(sf::VideoMode({1600, 1200}), "Space STG - Rocket Physics");
    window.setFramerateLimit(60);
    window.setMouseCursorVisible(false);

    auto& bgm = MusicPlayer::getInstance();
    bgm.play("assets/bgm.ogg", true);
    bgm.setVolume(10.f);

    Game game(window);
    game.run();

    return 0;
}