#pragma once
#include <SFML/Graphics.hpp>

const sf::Font& getSharedFont();
sf::Vector2f getMovementInput();

bool isPaused();