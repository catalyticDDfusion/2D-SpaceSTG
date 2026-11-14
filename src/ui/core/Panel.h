#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <memory>
#include "Instrument.h"
#include "Control.h"
#include "../../contract/CommandQueue.h"
#include "../../contract/TelemetrySnapshot.h"

// ============================================================
// Panel — 布局容器
// ============================================================

class Panel {
public:
    Panel() = default;

    void addInstrument(std::unique_ptr<Instrument> inst);
    void addControl(std::unique_ptr<UIControl> ctrl);

    void bind(const TelemetrySnapshot& snap);
    void handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     CommandQueue& cmdQueue);
    void render(sf::RenderWindow& window);
    void layoutForWindow(const sf::RenderWindow& window);

    std::vector<std::unique_ptr<Instrument>>& instruments() { return m_instruments; }
    std::vector<std::unique_ptr<UIControl>>&  controls()    { return m_controls; }

private:
    std::vector<std::unique_ptr<Instrument>> m_instruments;
    std::vector<std::unique_ptr<UIControl>>  m_controls;
};
