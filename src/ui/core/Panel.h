#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <memory>
#include "Instrument.h"
#include "../../contract/TelemetrySnapshot.h"

// ============================================================
// Panel — 布局容器
// ============================================================

class Panel {
public:
    Panel() = default;

    void addInstrument(std::unique_ptr<Instrument> inst);

    void bind(const TelemetrySnapshot& snap);
    void render(sf::RenderWindow& window);
    void layoutForWindow(const sf::RenderWindow& window);

    std::vector<std::unique_ptr<Instrument>>& instruments() { return m_instruments; }

private:
    std::vector<std::unique_ptr<Instrument>> m_instruments;
};
