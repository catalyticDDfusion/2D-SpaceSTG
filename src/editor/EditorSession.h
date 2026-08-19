#pragma once
#include "../ui/Widget.h"
#include "../world/aimBox.h"
#include "../shipyard/ShipConfigIO.h"
#include "../system/armor/ArmorSystem.h"
#include "ArmorEditor.h"
#include "ModuleEditor.h"
#include "ShipFileIO.h"
#include "EditorLayout.h"
#include <functional>
#include <string>
#include <vector>

// 编辑器模式：护甲 / 模块（同时只显示一个）
enum class EditorMode : uint8_t {
    Armor,    // 护甲编辑器（逐层/逐段）
    Modules,  // 模块编辑器（逐模块字段）
};

// ============================================================
// EditorSession — 舰船编辑器后端（文档 + 预览 + 两套子编辑器 + 文件 IO + 渲染）
// ============================================================
// states/EditorState 只保留 IGameState 接口壳，全部实现收拢于此。
//
// 数据流（单向，与游戏一致）：
//   cfg ←→ 子编辑器行控件；结构/字段变更 → 子编辑器置 needsPreview
//   → 事件尾部会话统一 rebuildPreview()（ClearGeometry + BuildArmorGeometry + 刷新重量标签）。
//
// 组件分层（避免循环引用）：
//   EditorSession → { ArmorEditor, ModuleEditor, ModFields, ShipFileIO, EditorLayout }
//   子编辑器只持 cfg 借用指针（m_shipDoc 成员地址稳定），不持有会话、不回头 include。
// ============================================================

class EditorSession {
public:
    EditorSession();
    void setOnBack(std::function<void()> cb) { m_onBack = std::move(cb); }

    void handleEvent(const sf::Event& event, sf::RenderWindow& window);
    void update(float deltaTime);
    void render(sf::RenderWindow& window);
    void layoutForWindow(const sf::RenderWindow& window);

private:
    // ── 文件列表 ──
    void openFileList();               // 扫描 data/ships → m_shipFiles，显示列表
    void loadShip(size_t idx);         // 加载舰船 → 重建预览装甲 + 两套子编辑器
    int  hitTestFileList(sf::Vector2i pixel) const;  // 命中行号，-1 无

    // ── 保存 ──
    void saveCurrent(const std::string& path);   // 序列化 cfg → 写文件（更新 m_currentPath）
    void beginSaveAs();                          // 打开 Save As 输入弹窗（预填当前文件名）
    void confirmSaveAs();                        // 校验并保存弹窗输入的名字

    // ── 预览 / 模式 ──
    void rebuildPreview();             // ClearGeometry + BuildArmorGeometry + 刷新重量标签
    void switchMode(EditorMode mode);  // 护甲 ⇄ 模块（重选子编辑器重建）

    // ── 文档 / 预览 / 模式 ──
    ShipConfigIO::ShipDocument m_shipDoc;   // 当前加载文档（cfg 字符串指向 strings 池）
    ArmorSystem m_armorPreview;             // 预览装甲几何（BuildArmorGeometry 构建）
    bool  m_shipLoaded = false;
    std::string m_currentPath;              // 当前保存目标（加载/保存的文件路径）
    EditorMode m_mode = EditorMode::Armor;
    float m_zoom = 1.f;
    sf::Vector2f m_winSize;                 // 最近窗口尺寸（layout 用）

    // ── 子编辑器（各自持有行控件；借用 m_shipDoc 指针）──
    ArmorEditor  m_armor;
    ModuleEditor m_module;

    // ── 共享 UI ──
    sf::Text m_titleText;
    sf::Text m_hintText;               // 列表为空时的提示
    sf::Text m_statusText;             // 校验错误提示（位置取当前子编辑器 statusY）
    sf::RectangleShape m_background;
    Button m_backButton;
    Button m_openButton;               // 右上角"打开"
    Button m_saveButton;               // 右上角"保存"
    Button m_saveAsButton;             // 右上角"另存为"
    Button m_modeArmorBtn;             // 顶部分段按钮
    Button m_modeModulesBtn;
    sf::FloatRect m_previewArea;       // 预览区（屏幕坐标）

    // ── 文件列表状态 ──
    bool m_listVisible = false;
    std::vector<std::string> m_shipFiles;   // data/ships/*.txt 文件名
    std::vector<sf::Text>    m_fileRows;    // 预建文本行（与 m_shipFiles 对齐）
    int  m_selectedFile = -1;
    sf::FloatRect m_listArea;               // 列表点击区域（屏幕坐标）

    // ── Save As 输入弹窗 ──
    bool   m_inputActive = false;
    TextInput m_inputBox;                   // 通用文本输入框（复用 Widget 组件）
    sf::Text m_promptLabel;                 // "Save As — file name:"
    sf::RectangleShape m_promptPanel;       // 弹窗面板
    Button m_okButton;
    Button m_cancelButton;

    MouseCrosshair m_mouseCrosshair;        // 鼠标十字指示器（OS 光标已隐藏，需自绘）
    std::function<void()> m_onBack;
};
