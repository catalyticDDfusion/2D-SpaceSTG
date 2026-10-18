#pragma once
#include "Page.h"
#include "MenuList.h"
#include "Widget.h"
#include "../world/aimBox.h"              // MouseCrosshair
#include "../shipyard/ShipConfigIO.h"     // 舰船文档（预览）
#include "../system/armor/ArmorSystem.h"  // 预览装甲几何
#include <SFML/Graphics.hpp>
#include <functional>
#include <memory>
#include <string>

struct ShipHardware;   // 预览硬件（装配器输出；仅 .cpp 使用，避免头依赖）

// ============================================================
// MainMenuPage — 主菜单页面（品牌 + 垂直索引菜单 + 右侧舰船转台）
// ============================================================
// 2026-10 重做：放射转盘 → 垂直索引列表；背景统一为近黑 + 微网格；
// 菜单选中 = 纸白实底反黑，右侧从 data/ships/*.txt 随机挑一艘船缓慢自转。
// 页面只负责背景 + 展示 + 准星 + 事件转发，回调仍由 Game 注入（API 不变）。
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
    void drawPreview(sf::RenderWindow& window);   // 右侧转台 + 舰船 + 舰名

    MenuList     m_menu;
    MouseCrosshair mouseCrosshair; // 鼠标指示（OS 光标已隐藏）

    // ── 文本 ──
    TextRender m_brand;      // SPACE STG
    TextRender m_subtitle;   // ROCKET PHYSICS / …
    TextRender m_menuLabel;  // MAIN MENU
    TextRender m_hint;       // ↑↓ / ENTER
    TextRender m_shipName;   // 预览舰名
    TextRender m_shipMeta;   // 预览副标
    TextRender m_empty;      // 无舰船数据时的占位

    // ── 右侧随机舰船展示 ──
    ShipConfigIO::ShipDocument m_previewDoc;   // 承载 cfg 的 const char* 字符串池
    ArmorSystem m_previewArmor;
    // 预览硬件（与 m_previewDoc 同寿命：弹种描述指向 doc 字符串池）。
    // 只作视觉数据源（炮管），不参与任何物理/逻辑更新。
    std::unique_ptr<ShipHardware> m_previewHardware;
    std::string m_previewName;
    sf::Vector2f m_previewLocalCenter{0.f, 0.f};  // 舰船几何包围盒中心（局部）
    float m_previewPxPerM = 8.f;                  // 按包围盒自适应：整艘船塞进转台
    float m_previewAngle = 0.f;                   // 自转角度（度）
    bool  m_previewReady = false;

    // ── 运行时布局缓存（layoutForWindow 写，drawPreview 读）──
    sf::Vector2f m_retCenter{0.f, 0.f};

    std::function<void()> onStartGame;
    std::function<void()> onExitGame;
    std::function<void()> onSettings;
    std::function<void()> onEditor;
};
