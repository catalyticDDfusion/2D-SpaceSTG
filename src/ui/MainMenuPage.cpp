#include "MainMenuPage.h"
#include "layout/MainMenuLayout.h"
#include "../shipyard/ShipConfigIO.h"
#include "../shipyard/ShipHardware.h"
#include "../world/ShipRenderer.h"
#include <algorithm>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

// ============================================================
// 构造
// ============================================================
// 菜单项顺序 = 扇面从选中位（0°）往下依次展开。
// 每项的 lambda 只调用页面的 std::function 成员，回调由 Game 事后注入
// （保持 MainMenuState/Game 的接线方式完全不变）。
MainMenuPage::MainMenuPage()
{
    m_radial.addItem("Start Game", [this]() { if (onStartGame) onStartGame(); });
    m_radial.addItem("Editor",     [this]() { if (onEditor)    onEditor(); });
    m_radial.addItem("Settings",   [this]() { if (onSettings)  onSettings(); });
    m_radial.addItem("Exit",       [this]() { if (onExitGame)  onExitGame(); });

    // 半透明黑色背景（保证转盘可读）
    backgroundDim.setFillColor(sf::Color(0, 0, 0, 180));
}

// ============================================================
// 生命周期 / 回调
// ============================================================

void MainMenuPage::onEnter() {
    loadRandomPreviewShip();   // 每次进入主菜单重新随机一艘
}

void MainMenuPage::onExit() {}

void MainMenuPage::setOnStartGame(std::function<void()> callback) { onStartGame = std::move(callback); }
void MainMenuPage::setOnExitGame(std::function<void()> callback)  { onExitGame  = std::move(callback); }
void MainMenuPage::setOnSettings(std::function<void()> callback)  { onSettings  = std::move(callback); }
void MainMenuPage::setOnEditor(std::function<void()> callback)    { onEditor    = std::move(callback); }

// ============================================================
// 右侧舰船展示：随机挑模板
// ============================================================
// 扫描候选目录（与 ShipConfigIO::findShipFile 搜索序一致）里的 *.txt，
// 随机打乱后逐个尝试加载，第一个成功者用于预览。
void MainMenuPage::loadRandomPreviewShip() {
    namespace fs = std::filesystem;

    static const char* const kDirs[] = {
        "data/ships", "assets/ships", "ships", "../data/ships", "../assets/ships"
    };

    std::vector<std::string> candidates;
    for (const char* dir : kDirs) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.is_regular_file() && entry.path().extension() == ".txt")
                candidates.push_back(entry.path().string());
        }
    }
    if (candidates.empty()) return;

    std::mt19937 rng(std::random_device{}());
    std::shuffle(candidates.begin(), candidates.end(), rng);

    for (const auto& path : candidates) {
        std::string err;
        if (!ShipConfigIO::load(m_previewDoc, path, &err)) continue;

        m_previewArmor.ClearGeometry();
        ShipHardware::BuildArmorGeometry(m_previewArmor, m_previewDoc.cfg);
        m_previewArmor.SetPosition({0.f, 0.f});
        m_previewArmor.SetRotation(0.f);
        m_previewAngle = 0.f;
        m_previewReady = true;
        return;
    }
}

// ============================================================
// 布局
// ============================================================

void MainMenuPage::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2u winSize = window.getSize();
    backgroundDim.setSize(sf::Vector2f(static_cast<float>(winSize.x),
                                       static_cast<float>(winSize.y)));
    m_radial.layoutForWindow(window);
}

// ============================================================
// 每帧
// ============================================================

void MainMenuPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_radial.handleEvent(event, window);
}

void MainMenuPage::update(float deltaTime) {
    m_radial.update(deltaTime);

    if (m_previewReady) {
        m_previewAngle += MainMenuLayout::SHIP_SPIN_DPS * deltaTime;
        if (m_previewAngle >= 360.f) m_previewAngle -= 360.f;
    }
}

void MainMenuPage::render(sf::RenderWindow& window) {
    window.draw(backgroundDim);
    m_radial.render(window);

    // ── 右侧舰船展示（整窗 view，无 viewport 裁剪 → 没有"框"）──
    if (m_previewReady) {
        const sf::Vector2u ws = window.getSize();
        const float w = static_cast<float>(ws.x);
        const float h = static_cast<float>(ws.y);
        const float s = MainMenuLayout::SHIP_PX_PER_M;   // 像素/米
        const float cx = w * MainMenuLayout::SHIP_CX_FRAC;
        const float cy = h * MainMenuLayout::SHIP_CY_FRAC;

        // 全窗 viewport，靠 size/center 实现缩放 + 把船原点摆到 (cx, cy)
        sf::View pv;
        pv.setSize({w / s, h / s});
        pv.setCenter({(w * 0.5f - cx) / s, (h * 0.5f - cy) / s});
        pv.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));

        m_previewArmor.SetPosition({0.f, 0.f});
        m_previewArmor.SetRotation(m_previewAngle);

        const sf::View saved = window.getView();
        window.setView(pv);
        ShipRenderer::draw(window, m_previewArmor);
        window.setView(saved);
    }

    mouseCrosshair.drawAt(window, 1.f);
}
