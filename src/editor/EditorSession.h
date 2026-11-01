#pragma once
#include "../ui/Widget.h"
#include "../world/aimBox.h"
#include "../shipyard/ShipConfigIO.h"
#include "../system/armor/ArmorSystem.h"
#include "ArmorEditor.h"
#include "ModuleEditor.h"
#include "EditorCanvas.h"
#include "ShipFileIO.h"
#include "EditorLayout.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

// 编辑器模式：护甲 / 挂载 / 模块库（同时只显示一个）
enum class EditorMode : uint8_t {
    Armor,    // 护甲编辑器（逐层/逐段，作用于舰船文档）
    Mount,    // 挂载编辑器（舰船文档的 [mount]：位置/朝向/射界/备弹/长宽）
    Library,  // 模块库编辑器（data/modules/*.txt 的模块定义）
};

// 编辑器种类（由入口页决定，会话生命周期内不变）
//   Ship   = 舰船编辑器：护甲 + 挂载两个页签
//   Module = 模块编辑器：只有模块定义（无页签）
enum class EditorKind : uint8_t { Ship, Module };

// ============================================================
// EditorSession — 舰船编辑器后端（文档 + 预览 + 子编辑器 + 文件 IO + 渲染）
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

    void setKind(EditorKind k);

    void handleEvent(const sf::Event& event, sf::RenderWindow& window);
    void update(float deltaTime);
    void render(sf::RenderWindow& window);
    void layoutForWindow(const sf::RenderWindow& window);

private:
    void openFileList();               // 按当前模式扫描（舰船 / 模块定义）→ 显示列表
    void loadFromList(size_t idx);     // 列表选中 → 加载舰船或模块定义（按 m_listMode）
    int  hitTestFileList(sf::Vector2i pixel) const;  // 命中行号，-1 无
    bool inCanvasArea(sf::Vector2i pixel) const;     // 预览区可交互范围（排除顶部按钮）

    void saveCurrent(const std::string& path);   // 序列化 → 写文件（更新 m_currentPath）
    void beginSaveAs();                          // 打开 Save As 输入弹窗（预填当前文件名）
    void confirmSaveAs();                        // 校验并保存弹窗输入的名字

    void newModule();                  // 生成新 id（唯一引用键）→ 按显示名写文件 → 刷新列表并打开
    void beginDeleteModule();          // 打开删除确认弹窗（含引用该 id 的舰船数）
    void confirmDeleteModule();        // 删文件 → 刷新列表
    std::string genModuleId(const std::string& baseSlug) const;   // 唯一 id（只增后缀，不复用）
    std::vector<std::string> referencedModuleIds() const;         // 全部舰船引用到的模块 id
    std::vector<std::string> shipsReferencing(const std::string& id) const;

    // ── 弹窗 ──
    enum class ModalKind : uint8_t { None, SaveAs, ConfirmDelete };
    bool modalOpen() const { return m_modalKind != ModalKind::None; }

    void rebuildPreview();             // ClearGeometry + BuildArmorGeometry + 刷新重量标签
    void switchMode(EditorMode mode);  // 护甲 ⇄ 挂载 ⇄ 模块库（重选子编辑器重建）

    // ── 单步撤回（Ctrl+Z）──
    // 每次会改 cfg 的操作前把当前 cfg 抄一份（单槽，覆盖旧快照）；Ctrl+Z 还原并清空。
    // 只快照 cfg、不碰 strings：cfg 里的 const char* 仍指向当前文档的字符串池。
    void pushUndo();
    void undoLastChange();
    void clearUndo() { m_undo.reset(); }

    bool isLibrary() const { return m_mode == EditorMode::Library; }
    bool hasDoc() const { return isLibrary() ? m_libLoaded : m_shipLoaded; }
    ShipConfigIO::ShipDocument& activeDoc() { return isLibrary() ? m_libDoc : m_shipDoc; }
    void rebuildActiveEditor();        // 按当前模式重建子编辑器行控件

    ShipConfigIO::ShipDocument m_shipDoc;   // 当前加载的舰船文档（cfg 字符串指向 strings 池）
    std::optional<ShipConfig> m_undo;       // 单槽撤回快照（cfg-only；文档切换时清空）
    ShipConfigIO::ShipDocument m_libDoc;    // 当前加载的模块定义文档（单模块）
    ArmorSystem m_armorPreview;             // 预览装甲几何（BuildArmorGeometry 构建）
    ArmorSystem m_modulePreview;            // 模块库预览（单模块、无层；BuildModules 构建）
    bool  m_shipLoaded = false;
    bool  m_libLoaded  = false;
    std::string m_currentPath;              // 当前保存目标（加载/保存的文件路径）
    std::string m_libPath;                  // 当前定义文件的【实际路径】（模块库；随显示名重命名而移动）
    EditorKind m_kind = EditorKind::Ship;   // 编辑器种类（入口页设定）
    EditorMode m_mode = EditorMode::Armor;
    sf::Vector2f m_winSize;                 // 最近窗口尺寸（layout 用）

    ArmorEditor  m_armor;
    ModuleEditor m_module;
    EditorCanvas m_canvas;                  // 预览区交互（相机/拾取/绘制/拖动）

    TextRender m_titleText;
    TextRender m_subtitleText;         // 标题下的小字（主页式 letter-spaced caption）
    TextRender m_hintText;             // 列表为空时的提示
    TextRender m_statusText;           // 状态/提示（位置取当前子编辑器 statusY）
    TextRender m_previewTag;           // 预览区左上角 "LIVE PREVIEW"
    TextRender m_previewInfo;          // 预览对象名/尺寸
    TextRender m_scaleText;            // 比例尺数值
    Button m_backButton;
    Button m_openButton;               // 右上角"打开"
    Button m_saveButton;               // 右上角"保存"
    Button m_saveAsButton;             // 右上角"另存为"
    Button m_newModButton;             // 右上角"新建模块"（仅模块库模式）
    Button m_delModButton;             // 右上角"删除模块文件"（仅模块库模式）
    Button m_modeArmorBtn;             // 顶部分段按钮（舰船编辑器：护甲 / 挂载）
    Button m_modeMountBtn;
    sf::FloatRect m_previewArea;       // 预览区（屏幕坐标）
    TextRender m_libHintText;          // 模块库模式：预览区提示

    bool m_listVisible = false;
    std::vector<std::string> m_shipFiles;   // 当前列表项（舰船文件名 / 模块定义文件名）
    std::vector<TextRender>  m_fileRows;    // 预建文本行（与 m_shipFiles 对齐）
    EditorMode m_listMode = EditorMode::Armor;  // 列表所属模式（决定点击后加载什么）
    int  m_selectedFile = -1;
    sf::FloatRect m_listArea;               // 列表点击区域（屏幕坐标）

    ModalKind  m_modalKind = ModalKind::None;
    TextInput  m_inputBox;                  // 通用文本输入框（复用 Widget 组件）
    TextRender m_promptLabel;               // "Save As — file name:"
    TextRender m_confirmText;               // 删除确认文案
    sf::RectangleShape m_promptPanel;       // 弹窗面板
    Button m_okButton;
    Button m_cancelButton;

    MouseCrosshair m_mouseCrosshair;        // 鼠标十字指示器（OS 光标已隐藏，需自绘）
    std::function<void()> m_onBack;
};
