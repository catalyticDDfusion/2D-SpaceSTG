#pragma once
#include "IGameState.h"
#include "../shipyard/ShipConfigIO.h"
#include "../ui/Widget.h"
#include "../ui/EditorWidgets.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class ArmorSystem;
// 属性面板字段控件基类（TextField/DropField 实现见 EditorState.cpp 匿名命名空间）。
// 必须在头文件内完整定义，否则 vector<unique_ptr<FieldWidget>> 的析构无法实例化。
struct FieldWidget {
    virtual ~FieldWidget() = default;
    virtual bool handleEvent(const sf::Event&, const sf::RenderWindow&) = 0;
    virtual void render(sf::RenderWindow&) = 0;
    virtual bool hasFocus() const { return false; }
};

// ============================================================
// EditorState — 舰船编辑器（独立于游戏，主菜单进入）
// ============================================================
// 三栏布局（固定 1600x1200 逻辑坐标）：
//   [0..400]  对象树：层/模块/负载分组，点击选择
//   [400..1180] 实时预览：scratch ArmorSystem + ShipRenderer
//   [1180..1600] 属性面板：当前选中对象的字段（TextInput/Dropdown）
// 顶部工具栏：Back / New / Open / Save / Save As / Test。
// 模态：Open（文件列表）/ SaveAs（文件名输入）。
//
// 设计原则（用户指定）：
//   - 无鼠标拖拽——所有参数通过数字/下拉输入，按值绘制。
//   - 独立于游戏进程——测试时 replace 到 PlayingState（auto 按 baseClass
//     决定测试为玩家舰还是敌舰），Back 回到主菜单。
//   - 可编辑 data/ships/ 下任意 txt 文件（list/open/new/save）。
// ============================================================

class EditorState : public IGameState {
public:
    EditorState();
    ~EditorState();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    void setWindow(sf::RenderWindow* w) { m_window = w; }

    using TestCallback = std::function<void(ShipConfigIO::ShipDocument player,
                                            ShipConfigIO::ShipDocument enemy)>;
    void setOnBack(std::function<void()> cb) { m_onBack = std::move(cb); }
    void setOnTest(TestCallback cb)          { m_onTest  = std::move(cb); }

    // 舰船数据目录（默认 "data/ships/"）
    void setShipsDir(const std::string& dir) { m_shipsDir = dir; }

private:
    // ── 选中目标 ──
    enum class Target {
        None, Ship, Combat, CombatNuke, Control,
        Layer, Section,
        Module, Gun, GunSlot, Launcher, LauncherProfile,
        Magazine, MagazineAmmo, MagazineWarhead,
        Ciws, Tank, Engine,
    };
    struct Sel {
        Target target = Target::None;
        int layer = -1;    // cfg.layers 下标
        int section = -1;  // hullSections 下标
        int module = -1;   // cfg.modules 下标
        int slot = -1;     // gun.slots 下标
    };
    struct TreeRow {
        std::string label;
        int depth = 0;
        Sel sel;
    };

    enum class Modal { None, Open, SaveAs };

    // ── 布局常量 ──
    static constexpr float TREE_W   = 400.f;
    static constexpr float PROPS_X  = 1180.f;
    static constexpr float TOOLBAR_H = 60.f;
    static constexpr float ROW_H    = 34.f;

    // ── 回调 / 窗口 ──
    sf::RenderWindow* m_window = nullptr;
    std::function<void()> m_onBack;
    TestCallback m_onTest;
    std::string m_shipsDir = "data/ships/";

    // ── 文档 / 文件 ──
    ShipConfigIO::ShipDocument m_doc;
    std::string m_filePath;      // 空 = 未保存
    std::string m_status;
    float m_statusTimer = 0.f;

    // ── 工具栏 ──
    Button m_btnBack, m_btnNew, m_btnOpen, m_btnSave, m_btnSaveAs, m_btnTest;
    sf::Text m_titleText;
    sf::Text m_fileText;

    // ── 树面板 ──
    std::vector<TreeRow> m_treeRows;
    float m_treeScroll = 0.f;
    Button m_btnAddLayer, m_btnAddModule, m_btnAddSection, m_btnRemove;

    // ── 属性面板 ──
    std::vector<std::unique_ptr<FieldWidget>> m_fields;
    Sel  m_sel;
    float m_propScroll = 0.f;

    // ── 预览 ──
    std::unique_ptr<ArmorSystem> m_armor;
    bool m_previewDirty = true;
    sf::FloatRect m_previewAABB;
    bool m_treeDirty = true;    // 树/标签需要重建
    bool m_fieldsDirty = true;  // 字段集合需要重建（角色/形状切换后下一帧）

    // ── 模态 ──
    Modal m_modal = Modal::None;
    std::vector<std::string> m_openFiles;
    float m_modalScroll = 0.f;
    TextInput m_saveNameInput;
    Button m_btnModalCancel, m_btnModalOk;
    bool m_pendingTest = false;

    // ── 内部 ──
    void newShip();
    void openShip(const std::string& path);
    void doSave();                     // 保存到 m_filePath（无路径 → 走 SaveAs）
    void finishSaveAs();               // 用当前输入的文件名保存
    void requestSaveAs();
    void requestTest();
    void launchTest();
    std::string validateShip() const;  // 空=可测试；否则返回错误说明
    bool saveToPath(const std::string& path);
    void setStatus(const std::string& s);

    void rebuildTree();                // 从 cfg 重建对象树（结构/命名变化时）
    void rebuildFields();              // 从 m_sel 重建属性字段
    bool anyFieldFocused() const;
    void releaseAllFieldFocus();
    void layoutFields();               // 按行号+滚动设置各字段控件位置
    std::string selTitle();            // 属性面板标题（当前选中对象名）
    static bool selMatches(const Sel& a, const Sel& b);

    void addLayer();  void addSection();
    void addModule(); void addSlot();
    void removeSelected();

    // 树/属性面板绘制与交互
    void drawTree(sf::RenderWindow& w);
    void drawProps(sf::RenderWindow& w);
    void drawToolbar(sf::RenderWindow& w);
    void handleTreeClick(const sf::Vector2f& p);
    // 预览中高亮选中的层/段/模块
    void drawSelectionHighlight(sf::RenderWindow& w);

    // 预览
    void rebuildPreviewIfDirty();
    void drawGrid(sf::RenderWindow& w, const sf::View& v);

    // 值解析（编辑字段用）
    static std::string fmtFloat(float v);
    static bool parseFloatStr(const std::string& s, float& out);
    static bool parseIntStr(const std::string& s, int& out);
    static bool parseColorStr(const std::string& s, sf::Color& out);
    static std::string colorToStr(const sf::Color& c);
    const char* internStr(const std::string& s) { return ShipConfigIO::intern(m_doc, s); }

    // 模态交互
    void handleModalEvent(const sf::Event& e, sf::RenderWindow& w);
    void renderModal(sf::RenderWindow& w);
    void scanShipFiles();

    // 几何是否存在（预览开关）
    bool hasGeometry() const { return !m_doc.cfg.layers.empty() || !m_doc.cfg.modules.empty(); }
};
