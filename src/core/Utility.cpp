#include "Utility.h"
#include <iostream>

const sf::Font& getSharedFont() {
    static sf::Font font;
    static bool loaded = false;
    static bool attempted = false;

    if (!attempted) {
        attempted = true;
        // Sarasa Term SC Regular（含中文）：单个 .ttf
        loaded = font.openFromFile("assets/SarasaTermSC-Regular.ttf");
        if (!loaded) {
            std::cerr << "Failed to load font: SarasaTermSC-Regular.ttf" << std::endl;
        }
    }
    return font;
}