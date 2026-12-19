#include "MainMenuPage.h"
#include "UiTheme.h"
#include "layout/MainMenuLayout.h"
#include "../shipyard/ShipHardware.h"
#include "../world/ShipRenderer.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

// ============================================================
// 发布开关：主菜单是否提供 Ship / Module Editor 入口
//   0 = 面向玩家的发布版（不希望玩家自己改舰船 / 模块）
//   1 = 开发用，拿回入口。编辑器代码一直保留可编译，只控制这一个菜单项。
//   发布构建通过 CMake 选项 -DSPACESTG_ENABLE_EDITOR=OFF 关闭；普通构建默认开启。
// ============================================================
#ifndef ENABLE_SHIP_EDITOR_UI
#define ENABLE_SHIP_EDITOR_UI 1
#endif

using namespace MainMenuLayout;

MainMenuPage::MainMenuPage()
    : m_previewHardware(std::make_unique<ShipHardware>())
{
    m_menu.addItem("START GAME", [this]() { if (onStartGame) onStartGame(); });
#if ENABLE_SHIP_EDITOR_UI
    m_menu.addItem("EDITOR",     [this]() { if (onEditor)    onEditor(); });
#endif
    m_menu.addItem("SETTINGS",   [this]() { if (onSettings)  onSettings(); });
    m_menu.addItem("EXIT",       [this]() { if (onExitGame)  onExitGame(); });
    m_menu.setTextSizes(32, 12);

    m_brand.setText("SPACE STG");
    m_brand.setCharacterSize(BRAND_SIZE);
    m_brand.setLetterSpacing(1.08f);
    m_brand.setColor(UiTheme::paper(240));

    m_subtitle.setText("WORK_IN_PROGRESS");
    m_subtitle.setCharacterSize(12);
    m_subtitle.setLetterSpacing(1.85f);
    m_subtitle.setColor(UiTheme::paper(108));

    m_menuLabel.setText("MAIN MENU");
    m_menuLabel.setCharacterSize(10);
    m_menuLabel.setLetterSpacing(2.1f);
    m_menuLabel.setColor(UiTheme::paper(88));

    m_hint.setText("↑ ↓   SELECT          ENTER   CONFIRM");
    m_hint.setCharacterSize(12);
    m_hint.setLetterSpacing(1.25f);
    m_hint.setColor(UiTheme::paper(92));

    m_shipName.setCharacterSize(21);
    m_shipName.setLetterSpacing(1.1f);
    m_shipName.setColor(UiTheme::paper(224));

    m_empty.setText("NO HULL DATA");
    m_empty.setCharacterSize(14);
    m_empty.setLetterSpacing(1.6f);
    m_empty.setColor(UiTheme::paper(110));
}

MainMenuPage::~MainMenuPage() = default;   // 见头文件：unique_ptr 需完整类型

// ============================================================
// 生命周期 / 回调
// ============================================================

void MainMenuPage::onEnter() {
    loadRandomPreviewShip();
    m_menu.setSelected(0);
}

void MainMenuPage::onExit() {}

void MainMenuPage::setOnStartGame(std::function<void()> callback) { onStartGame = std::move(callback); }
void MainMenuPage::setOnExitGame(std::function<void()> callback)  { onExitGame  = std::move(callback); }
void MainMenuPage::setOnSettings(std::function<void()> callback)  { onSettings  = std::move(callback); }
void MainMenuPage::setOnEditor(std::function<void()> callback)    { onEditor    = std::move(callback); }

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
        ShipHardware::Build(*m_previewHardware, m_previewArmor, m_previewDoc.cfg, /*ownerType=*/0);
        m_previewArmor.SetPosition({0.f, 0.f});
        m_previewArmor.SetRotation(SHIP_HEADING_DEG + 90.f);
        m_previewReady = true;

        const auto& plates = m_previewArmor.GetPlates();
        sf::Vector2f lo(1e30f, 1e30f), hi(-1e30f, -1e30f);
        for (const auto& p : plates) {
            lo.x = std::min(lo.x, p.localA.x); lo.y = std::min(lo.y, p.localA.y);
            lo.x = std::min(lo.x, p.localB.x); lo.y = std::min(lo.y, p.localB.y);
            hi.x = std::max(hi.x, p.localA.x); hi.y = std::max(hi.y, p.localA.y);
            hi.x = std::max(hi.x, p.localB.x); hi.y = std::max(hi.y, p.localB.y);
        }
        if (hi.x > lo.x && hi.y > lo.y) {
            m_previewLocalCenter = (lo + hi) * 0.5f;
            const float diag = std::hypot(hi.x - lo.x, hi.y - lo.y);
            m_previewPxPerM = std::clamp(PREVIEW_DIAGONAL_PX / std::max(diag, 1.f),
                                         PREVIEW_MIN_PX_PER_M, PREVIEW_MAX_PX_PER_M);
        } else {
            m_previewLocalCenter = {0.f, 0.f};
            m_previewPxPerM = 8.f;
        }

        m_previewName = (m_previewDoc.cfg.name && *m_previewDoc.cfg.name)
                      ? m_previewDoc.cfg.name : "UNNAMED HULL";
        m_shipName.setText(m_previewName);
        return;
    }
}


void MainMenuPage::layoutForWindow(const sf::RenderWindow& window) {
    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float w = ws.x;
    const float h = ws.y;

    // 品牌
    const float brandY = h * BRAND_Y_FRAC;
    m_brand.setLeftCentered({BRAND_X, brandY});
    m_subtitle.setLeftCentered({BRAND_X + 2.f, brandY + SUB_DY});
    m_menuLabel.setLeftCentered({BRAND_X + 2.f, h * MENU_Y_FRAC + MENU_LABEL_DY});

    // 菜单
    const float menuX = std::max(BRAND_X, w * MENU_X_FRAC);
    const float menuW = std::clamp(w * MENU_W_FRAC, MENU_W_MIN, MENU_W_MAX);
    const float rowH  = std::clamp(h * ROW_H_FRAC, ROW_H_MIN, ROW_H_MAX);
    const float firstCenterY = h * MENU_Y_FRAC;
    m_menu.setGeometry({menuX, firstCenterY - rowH * 0.5f}, menuW, rowH);

    m_hint.setLeftCentered({BRAND_X + 2.f, h - HINT_DY});

    // 右侧转台
    m_retCenter = {w * SHIP_CX_FRAC, h * SHIP_CY_FRAC};
    m_shipName.setCentered({m_retCenter.x, m_retCenter.y + SHIP_LABEL_DY});
    m_empty.setCentered(m_retCenter);
    if (!m_previewName.empty()) m_shipName.setText(m_previewName);
}


void MainMenuPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    m_menu.handleEvent(event, window);
}

void MainMenuPage::update(float deltaTime) {
    m_menu.update(deltaTime);
}

void MainMenuPage::drawPreview(sf::RenderWindow& window) {
    const sf::Vector2f c = m_retCenter;

    if (!m_previewReady) {
        m_empty.draw(window);
        return;
    }

    // ── 舰船：独立 view 平移 + 缩放，整窗 viewport（没有“框”）──
    // ★ 本页跑在逻辑画布上：pv 的尺寸用画布，映射回窗口时自动带 1.5× 缩放。
    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float w = ws.x;
    const float h = ws.y;
    const float s = m_previewPxPerM;

    m_previewArmor.SetPosition({0.f, 0.f});
    // ★ +90 与 ShipEntity::syncVisuals() 同约定（几何船头朝装甲局部 −y）。
    m_previewArmor.SetRotation(SHIP_HEADING_DEG + 90.f);

    // 让“装甲几何包围盒中心”精确落在转台中心：船再长也不会跑出圈。
    const sf::Vector2f worldCenter = m_previewArmor.LocalToWorld(m_previewLocalCenter);

    sf::View pv;
    pv.setSize({w / s, h / s});
    pv.setCenter({worldCenter.x + (w * 0.5f - c.x) / s,
                  worldCenter.y + (h * 0.5f - c.y) / s});
    pv.setViewport(sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));

    std::vector<BarrelRenderInfo> barrels;
    if (m_previewHardware)
        m_previewHardware->collectBarrels(barrels, m_previewArmor.GetPosition(), SHIP_HEADING_DEG);

    const sf::View saved = window.getView();
    window.setView(pv);
    ShipRenderer::draw(window, m_previewArmor, {}, {}, barrels);
    window.setView(saved);

    m_shipName.draw(window);
}

void MainMenuPage::render(sf::RenderWindow& window) {
    UiTheme::drawBackdrop(window, true);

    const sf::Vector2f ws = UiTheme::canvasSize(window);
    const float h = ws.y;

    drawPreview(window);

    m_brand.draw(window);
    m_subtitle.draw(window);
    const float ruleY = h * BRAND_Y_FRAC + RULE_DY;
    UiTheme::drawHLine(window, BRAND_X, BRAND_X + RULE_W, ruleY, UiTheme::paper(42), 1.f);

    m_menuLabel.draw(window);
    m_menu.render(window);
    m_hint.draw(window);

    UiTheme::drawCornerMarksIn(window, ws, 28.f, 22.f, UiTheme::paper(42), 1.f);

    mouseCrosshair.drawAt(window, 1.f);
}
