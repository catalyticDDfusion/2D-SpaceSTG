#pragma once
#include "../ui/Widget.h"
#include "../shipyard/ShipConfigIO.h"
#include "../editor/ModFields.h"
#include <functional>
#include <string>
#include <utility>
#include <vector>

// ============================================================
// ModuleEditor — 模块编辑器（左侧模块列表 + 手风琴展开字段）
// ============================================================
// 两种编辑目标（同一套字段行/下拉机制，行集合按模式切换）：
//   * Def   —— 模块定义（data/modules/*.txt）：只编辑固有属性，不含实例参数。
//   * Mount —— 舰船挂载实例（[mount]）：挂载键下拉 + 位置/朝向 + 角色实例参数。
// 左侧列表列出全部模块；点击某行 → 该行下方展开字段并自动高亮预览；滚轮上下滚动。
// 数据流：cfg ←→ 行控件。结构变更（增删模块/槽位/候选弹种、换挂载定义）→ rebuild；
// 字段提交（Enter / 失焦）→ commitModField 只改 cfg + 置 needsPreview，不重建控件。
// ============================================================

// 编辑模式（由会话在 rebuild 前设置）
enum class ModEditMode : uint8_t { Def, Mount };

enum class ModWidget : uint8_t { Input, EnumBtn, BoolBtn, OpBtn, ReadOnly };
struct ModRow {
    ModWidget   widget = ModWidget::Input;
    ModFieldKey key;
    TextInput box;
    Button    btn;
    TextRender label;
    TextRender value;       // ReadOnly 行的数值
};

// 延迟结构操作（防按钮回调里 erase 迭代器失效）
enum class ModOp { None, AddModule, DelModule, AddGunSlot, DelGunSlot, AddMagSlot, DelMagSlot, DelCandidate };

class ModuleEditor {
public:
    ModuleEditor();

    void setStatus(std::function<void(const std::string&)> cb);
    // 撤回钩子：任何会改 cfg 的操作在写入前调用（会话保存单槽快照）。
    void setOnBeforeChange(std::function<void()> cb) { m_onBeforeChange = std::move(cb); }

    // 编辑模式（切换后必须由会话调用 rebuild 重建行控件）
    void setMode(ModEditMode m) { m_editMode = m; }
    ModEditMode mode() const { return m_editMode; }

    void clear();                                   // 清空全部行控件 + 模块状态（Open 重新选船时）
    void rebuild(ShipConfigIO::ShipDocument& doc, sf::Vector2f winSize);  // cfg → 列表 + 选中模块字段
    void handleEvent(const sf::Event& event, sf::RenderWindow& window);
    void layout(sf::Vector2f winSize);              // 按窗口尺寸重排（resize 用）
    void render(sf::RenderWindow& window);

    bool consumeNeedsPreview();                     // 会话在事件尾部轮询
    int  selectedModule() const { return m_selModule; }  // 会话预览高亮
    void selectModule(int mi);                      // 画布点选 → 列表滚到/展开该模块
    void commitFocused();                           // 失焦提交（切页/切模块前调用）
    bool isEditingText() const;                     // 画布按键门控
    float statusY() const { return m_statusY; }     // 状态行 y（面板内容底部，会话绘制用）

private:
    void layoutModEditor();
    void buildDefRows(ShipModule& M, int mi);       // 定义行集合（固有属性）
    void buildMountRows(ShipModule& M, int mi);     // 挂载行集合（实例参数）
    void applyMountDef(int mi, int idx);            // 换挂载定义 → 重新解析该模块
    const std::vector<const char*>* magCand() const;  // 弹种下拉候选（挂载模式=定义候选清单）
    bool showNav() const { return m_editMode == ModEditMode::Mount; }  // 库模式单文件单模块
    void addModInput(const char* label, int mi, ModField f, int extra);
    void addModEnum(const char* label, int mi, ModField f, int extra);
    void addModBool(const char* label, int mi, ModField f, int extra);
    void addModReadOnly(const char* label, const std::string& value);
    void addModOp(const char* label, const char* text, ModOp op, int mi, int extra);
    ModRow* findModRow(int mi, ModField f, int extra);
    void commitModField(const ModFieldKey& key);   // 校验并写回 cfg
    void toggleDropdown(int rowIdx);               // 枚举按钮：打开/关闭下拉菜单
    bool handleDropdownEvent(const sf::Event& event);  // 下拉模态输入：选择选项 / 关闭
    sf::FloatRect dropdownRect(int rowIdx) const;  // 下拉菜单矩形（点击判定/绘制）
    void drawDropdown(sf::RenderWindow& window);   // 渲染打开的下拉菜单
    void toggleModBool(const ModFieldKey& key);    // 布尔按钮：取反
    void setModOp(ModOp op, int extra);
    void applyModOps();                            // 延迟执行模块/槽位增删

    // ── 左侧列表（手风琴 + 滚动）──
    sf::FloatRect contentArea() const;             // 可滚动内容区（屏幕坐标）
    float contentTop() const;
    float contentBottom() const;
    void  scrollBy(float dy);
    void  ensureSelectedVisible();      // 只保证标题在视野内（字段编辑重建用）
    void  scrollSelectedToTop();        // 新选中：标题滚到内容区顶部（展开字段可见）
    void  selectFromList(int mi);
    void  drawContent(sf::RenderWindow& window);   // 列表 + 字段行（带裁剪）
    void  drawScrollbar(sf::RenderWindow& window);

    ShipConfigIO::ShipDocument* m_doc = nullptr;   // 借用指针（会话文档，地址稳定）
    sf::Vector2f m_winSize{};
    std::function<void(const std::string&)> m_setStatus;
    std::function<void()> m_onBeforeChange;
    bool m_needsPreview = false;
    float m_statusY = 0.f;
    ModEditMode m_editMode = ModEditMode::Def;     // 当前编辑目标（定义 / 挂载实例）
    const ShipModule* m_def = nullptr;             // 当前挂载引用的定义（弹种候选来源）

    int      m_selModule = -1;             // 当前选中/展开模块下标
    bool     m_modRebuildPending = false;  // 行结构变化 → 重建（防迭代器失效）
    ModOp    m_modOp = ModOp::None;
    int      m_modOpExtra = -1;
    std::vector<ModRow> m_modRows;         // 当前选中模块的字段行
    int      m_openDropdown = -1;          // 打开的下拉菜单行下标（-1 = 无）
    Button   m_modDelBtn;                  // 删除当前模块
    Button   m_modAddBtn;                  // 新增模块
    TextRender m_modTitle;                 // 面板标题

    std::vector<TextRender>    m_headerTexts;      // 每个模块一行标题
    std::vector<sf::FloatRect> m_headerRects;      // 标题行命中区（屏幕坐标）
    std::vector<float>         m_headerContentY;   // 标题行内容坐标（不含滚动）
    std::vector<float>         m_rowY;             // 字段行屏幕 y（含滚动）
    float m_scroll = 0.f;                          // 当前滚动量（像素）
    float m_contentH = 0.f;                        // 内容总高
};
