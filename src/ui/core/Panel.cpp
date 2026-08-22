#include "Panel.h"

void Panel::addInstrument(std::unique_ptr<Instrument> inst) {
    m_instruments.push_back(std::move(inst));
}

void Panel::addControl(std::unique_ptr<UIControl> ctrl) {
    m_controls.push_back(std::move(ctrl));
}

void Panel::bind(const TelemetrySnapshot& snap) {
    for (auto& inst : m_instruments) {
        inst->bind(snap);
    }
}

void Panel::handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                         CommandQueue& cmdQueue) {
    for (auto& ctrl : m_controls) {
        ctrl->handleEvent(event, window, cmdQueue);
    }
}

void Panel::render(sf::RenderWindow& window) {
    for (auto& inst : m_instruments) {
        inst->render(window);
    }
    for (auto& ctrl : m_controls) {
        ctrl->render(window);
    }
}

void Panel::layoutForWindow(const sf::RenderWindow& window) {
    for (auto& inst : m_instruments) {
        inst->layoutForWindow(window);
    }
    for (auto& ctrl : m_controls) {
        ctrl->layoutForWindow(window);
    }
}
