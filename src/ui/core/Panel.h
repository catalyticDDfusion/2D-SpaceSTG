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
// 管理一组 Instrument 和 UIControl 的布局与渲染。
// 简单实现：手动指定子元素位置（未来可扩展为自动堆叠）。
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

    // 直接访问 children（简单场景下外部直接操作用）
    std::vector<std::unique_ptr<Instrument>>& instruments() { return m_instruments; }
    std::vector<std::unique_ptr<UIControl>>&  controls()    { return m_controls; }

private:
    std::vector<std::unique_ptr<Instrument>> m_instruments;
    std::vector<std::unique_ptr<UIControl>>  m_controls;
};
