#include "Panel.h"

void Panel::addInstrument(std::unique_ptr<Instrument> inst) {
    m_instruments.push_back(std::move(inst));
}

void Panel::bind(const TelemetrySnapshot& snap) {
    for (auto& inst : m_instruments) {
        inst->bind(snap);
    }
}

void Panel::render(sf::RenderWindow& window) {
    for (auto& inst : m_instruments) {
        inst->render(window);
    }
}

void Panel::layoutForWindow(const sf::RenderWindow& window) {
    for (auto& inst : m_instruments) {
        inst->layoutForWindow(window);
    }
}
