#pragma once
#include "IGameState.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include "../shipyard/ShipConfigIO.h"
#include "../system/armor/ArmorSystem.h"
#include <functional>
#include <string>
#include <vector>

// ============================================================
// EditorState — 舰船编辑器
// ============================================================
// 功能:
//   1. 右上角 "Open" → 扫描 data/ships/*.txt 显示文件列表
//   2. 点击文件 → ShipConfigIO::load → 重建 ArmorSystem 几何
//   3. 右侧预览区渲染舰船（ShipRenderer，与游戏循环一致）+ 滚轮缩放
//   4. 左侧护甲编辑器：逐层/逐段行编辑（删层/删点/加层/加顶点 + 字段输入框）
//      所有修改直接写入 cfg 并重建预览；Save / Save As 序列化 cfg 落盘。
// ============================================================

// ── 护甲编辑器行控件：一个字段 = 一个 TextInput，按 (layer, section, kind) 定位 ──
enum class FieldKind : uint8_t {
    LayerMaterial,   // 层：材料（Steel/Tungsten/...）
    LayerThickness,  // 层：厚度 (m)
    SecYStart, SecYEnd, SecWStart, SecWEnd,  // 段：坐标 (m)
    SecSegments,     // 段：边数
};
struct FieldKey {
    int layer   = -1;
    int section = -1;            // <0 = 层字段，>=0 = 该层段
    FieldKind kind = FieldKind::LayerMaterial;
};
struct RowInput {
    TextInput box;
    FieldKey  key;
};

class EditorState : public IGameState {
public:
    EditorState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    void setOnBack(std::function<void()> cb) { m_onBack = std::move(cb); }
    void layoutForWindow(const sf::RenderWindow& window);

private:
    // ── 文件列表 ──
    void openFileList();               // 扫描 data/ships → m_shipFiles，显示列表
    void loadShip(size_t idx);         // 加载舰船 → 重建预览装甲 + 护甲编辑器
    int  hitTestFileList(sf::Vector2i pixel) const;  // 命中行号，-1 无

    // ── 保存 ──
    void saveCurrent(const std::string& path);   // 序列化 cfg → 写文件（更新 m_currentPath）
    void beginSaveAs();                          // 打开 Save As 输入弹窗（预填当前文件名）
    void confirmSaveAs();                        // 校验并保存弹窗输入的名字

    // ── 护甲编辑器 ──
    enum class PendingOp { None, DeleteLayer, DeleteSection, AddLayer, AddSection };
    void rebuildArmorEditor();      // cfg → 重建全部行控件 + 布局 + 预览（结构变更后）
    void layoutArmorEditor();       // 按窗口尺寸重排所有行控件（resize 用）
    void rebuildPreview();          // ClearGeometry + BuildArmorGeometry + 刷新重量标签
    void clearArmorEditor();        // 清空全部行控件（Open 重新选船时）
    void commitField(const FieldKey& key);        // 校验并写回 cfg + 重建预览
    void setPending(PendingOp op, int layer, int section);
    void applyPendingOp();          // 延迟执行结构变更（防迭代器失效）
    void toggleReflect(int layerIdx);
    void addRow(const FieldKey& key, const std::string& text);
    std::string fieldString(const FieldKey& key) const;  // cfg 当前值 → 规范字符串

    sf::Text m_titleText;
    sf::Text m_hintText;               // 列表为空时的提示
    Button   m_backButton;
    Button   m_openButton;             // 右上角"打开"
    Button   m_saveButton;             // 右上角"保存"
    Button   m_saveAsButton;           // 右上角"另存为"
    sf::RectangleShape m_background;

    // ── 文件列表状态 ──
    bool m_listVisible = false;
    std::vector<std::string> m_shipFiles;   // data/ships/*.txt 文件名
    std::vector<sf::Text>    m_fileRows;    // 预建文本行（与 m_shipFiles 对齐）
    int  m_selectedFile = -1;
    sf::FloatRect m_listArea;               // 列表点击区域（屏幕坐标）

    // ── 右侧预览区 ──
    sf::FloatRect m_previewArea;            // 预览区（屏幕坐标）
    float m_zoom = 1.f;
    bool  m_shipLoaded = false;
    ShipConfigIO::ShipDocument m_shipDoc;   // 当前加载文档（cfg 字符串指向 strings 池）
    ArmorSystem m_armorPreview;             // 预览装甲几何（BuildArmorGeometry 构建）
    std::string m_currentPath;              // 当前保存目标（加载/保存的文件路径）

    // ── 护甲编辑器（左侧面板，加载后显示）──
    sf::Vector2f m_winSize;                 // 最近窗口尺寸（layout 用）
    std::vector<RowInput> m_armorRows;      // 所有字段输入框（层字段 + 段字段）
    std::vector<Button>   m_delLayerBtns;   // 每层：删层
    std::vector<Button>   m_reflectBtns;    // 每层：反射切换
    std::vector<Button>   m_delSectionBtns; // 每段：删点
    std::vector<Button>   m_addSectionBtns; // 每层：＋顶点
    std::vector<sf::Text> m_weightLabels;   // 每层：总重量
    Button   m_addLayerBtn;                 // 底部：＋层
    sf::Text m_armorHint;                   // 行格式提示
    sf::Text m_statusText;                  // 校验错误提示
    PendingOp m_pendingOp = PendingOp::None;
    int m_pendingLayer = -1;
    int m_pendingSection = -1;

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
