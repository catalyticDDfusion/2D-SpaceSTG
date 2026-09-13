#pragma once
#include "Page.h"
#include "RadialMenu.h"
#include "../world/aimBox.h"              // MouseCrosshair
#include "../shipyard/ShipConfigIO.h"     // 舰船文档（预览）
#include "../system/armor/ArmorSystem.h"  // 预览装甲几何
#include <SFML/Graphics.hpp>
#include <functional>
#include <memory>

struct ShipHardware;   // 预览硬件（装配器输出；仅 .cpp 使用，避免头依赖）

// ============================================================
// MainMenuPage — 主菜单页面（放射式转盘 + 右侧随机舰船展示）
// ============================================================
// 菜单项由 RadialMenu 承载：轴心在左，选项绕轴心放射展开，选中项高亮。
// 右侧从 data/ships/*.txt 随机挑一艘船，固定位置缓慢自转展示。
// 页面只负责背景 + 展示 + 准星 + 转发事件，回调仍由 Game 注入（API 不变）。
// ============================================================
class MainMenuPage : public Page {
public:
    MainMenuPage();
    ~MainMenuPage();   // 定义在 .cpp：unique_ptr<ShipHardware> 需要完整类型

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口：Game 类在构造时注入回调
    void setOnStartGame(std::function<void()> callback);
    void setOnExitGame(std::function<void()> callback);
    void setOnSettings(std::function<void()> callback);
    void setOnEditor(std::function<void()> callback);

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    void loadRandomPreviewShip();   // 扫描舰船模板 → 随机挑一艘 → 构建预览装甲

    RadialMenu     m_radial;
    MouseCrosshair mouseCrosshair; // 鼠标指示（OS 光标已隐藏）
    sf::RectangleShape backgroundDim;

    // ── 右侧随机舰船展示 ──
    ShipConfigIO::ShipDocument m_previewDoc;   // 承载 cfg 的 const char* 字符串池
    ArmorSystem m_previewArmor;
    // 预览硬件（与 m_previewDoc 同寿命：弹种描述指向 doc 字符串池）。
    // 只作视觉数据源（炮管），不参与任何物理/逻辑更新。
    std::unique_ptr<ShipHardware> m_previewHardware;
    float m_previewAngle = 0.f;                // 自转角度（度）
    bool  m_previewReady = false;

    std::function<void()> onStartGame;
    std::function<void()> onExitGame;
    std::function<void()> onSettings;
    std::function<void()> onEditor;
};
