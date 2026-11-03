#include "Ui.h"
#include "layout/DefaultLayout.h"
#include <algorithm>

// ============================================================
// 倾斜发射器弹药格 — UI 集成（第一组对称对 / 单块）
// ============================================================
// 数据/绘制都在 RailAmmoWidget；这里按 snapshot.modules[].pairId 组对。
// ============================================================

void GameUI::updateRailAmmo(const TelemetrySnapshot& snap) {
    const auto& rails = snap.railLaunchers;
    if (rails.empty()) {
        m_railAmmo.clear();
        return;
    }

    auto moduleAt = [&](int moduleId) -> const TelemetrySnapshot::ModuleStatus* {
        if (moduleId < 0 || moduleId >= static_cast<int>(snap.modules.size()))
            return nullptr;
        return &snap.modules[static_cast<size_t>(moduleId)];
    };

    // 优先选源实例（非镜像）；找不到就退回第一个。
    int aIdx = 0;
    for (int i = 0; i < static_cast<int>(rails.size()); ++i) {
        const auto* m = moduleAt(rails[static_cast<size_t>(i)].moduleId);
        if (m && !m->mirrored) { aIdx = i; break; }
    }

    const auto* aMod = moduleAt(rails[static_cast<size_t>(aIdx)].moduleId);
    const int pairId = aMod ? aMod->pairId : -1;

    int bIdx = -1;
    if (pairId >= 0) {
        for (int i = 0; i < static_cast<int>(rails.size()); ++i) {
            if (i == aIdx) continue;
            const auto* m = moduleAt(rails[static_cast<size_t>(i)].moduleId);
            if (m && m->pairId == pairId) { bIdx = i; break; }
        }
    }

    // 模块名只画一份：优先源实例名；源为空则用镜像名。
    const char* name = aMod ? aMod->name : "";
    if ((!name || !*name) && bIdx >= 0) {
        const auto* bMod = moduleAt(rails[static_cast<size_t>(bIdx)].moduleId);
        if (bMod) name = bMod->name;
    }

    m_railAmmo.setData(rails[static_cast<size_t>(aIdx)],
                       (bIdx >= 0) ? &rails[static_cast<size_t>(bIdx)] : nullptr,
                       name);
}

void GameUI::renderRailAmmo(sf::RenderWindow& window) {
    if (!m_railAmmo.visible()) return;

    const sf::Vector2u ws = window.getSize();
    m_railAmmo.setPosition(
        {AmmoSelectLayout::LEFT_MARGIN,
         std::max(0.f, (static_cast<float>(ws.y) - m_railAmmo.height()) * 0.5f)});
    m_railAmmo.render(window);
}

void GameUI::updateGunAmmo(const TelemetrySnapshot& snap) {
    m_gunAmmo.setData(snap.mainGuns.empty() ? nullptr : &snap.mainGuns.front());
}

void GameUI::renderGunAmmo(sf::RenderWindow& window) {
    if (!m_gunAmmo.visible()) return;

    const sf::Vector2u ws = window.getSize();
    const float y = m_railAmmo.visible()
        ? (m_railAmmo.bottom() + 12.f)
        : std::max(0.f, (static_cast<float>(ws.y) - m_gunAmmo.height()) * 0.5f);
    m_gunAmmo.setPosition({AmmoSelectLayout::LEFT_MARGIN, y});
    m_gunAmmo.render(window);
}
