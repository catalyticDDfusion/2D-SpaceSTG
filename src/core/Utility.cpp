#include "Utility.h"
#include <iostream>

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