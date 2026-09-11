#pragma once
#include "../ui/Widget.h"
#include "../shipyard/ShipConfigIO.h"
#include "../editor/ModFields.h"
#include <functional>
#include <string>
#include <vector>

// ============================================================
// ModuleEditor — 模块编辑器（逐模块字段行 + 枚举下拉）
// ============================================================
// 两种编辑目标（同一套行控件/下拉机制，行集合按模式切换）：
//   * Def   —— 模块定义（data/modules/*.txt）：只编辑固有属性，不含实例参数。
//              库模式单文件单模块，导航按钮隐藏。
//   * Mount —— 舰船挂载实例（[mount]）：挂载键下拉 + 位置/朝向 + 角色实例参数
//              （火炮/CIWS 射界+逐槽备弹、储罐长宽、弹药架逐槽弹种+数量）。
// 数据流：cfg ←→ 行控件。每次显示一个模块（Prev/Next 导航）。
// 结构变更（增删模块/槽位/候选弹种、换挂载定义）→ m_modRebuildPending → rebuild 整组重建；
// 字段提交（Enter / 失焦）→ commitModField 只改 cfg + 置 needsPreview，不重建控件。
// 只持 cfg 借用指针（m_doc，会话文档生命周期内稳定），不拥有文档。
// 预览重建由会话统一执行：本编辑器置 m_needsPreview，会话轮询消费。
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

    // 错误提示回调（会话注入：写到共享状态行）
    void setStatus(std::function<void(const std::string&)> cb);

    // 编辑模式（切换后必须由会话调用 rebuild 重建行控件）
    void setMode(ModEditMode m) { m_editMode = m; }
    ModEditMode mode() const { return m_editMode; }

    void clear();                                   // 清空全部行控件 + 模块状态（Open 重新选船时）
    void rebuild(ShipConfigIO::ShipDocument& doc, sf::Vector2f winSize);  // cfg → 重建当前模块全部行控件
    void handleEvent(const sf::Event& event, sf::RenderWindow& window);
    void layout(sf::Vector2f winSize);              // 按窗口尺寸重排（resize 用）
    void render(sf::RenderWindow& window);

    bool consumeNeedsPreview();                     // 会话在事件尾部轮询
    int  selectedModule() const { return m_selModule; }  // 会话预览高亮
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

    ShipConfigIO::ShipDocument* m_doc = nullptr;   // 借用指针（会话文档，地址稳定）
    sf::Vector2f m_winSize{};
    std::function<void(const std::string&)> m_setStatus;
    bool m_needsPreview = false;
    float m_statusY = 0.f;
    ModEditMode m_editMode = ModEditMode::Def;     // 当前编辑目标（定义 / 挂载实例）
    float m_rowTop = 0.f;                          // 字段行起始 y（导航行隐藏时上移）
    const ShipModule* m_def = nullptr;             // 当前挂载引用的定义（弹种候选来源）

    int      m_selModule = -1;             // 当前选中模块下标
    bool     m_modRebuildPending = false;  // 行结构变化 → 重建（防迭代器失效）
    ModOp    m_modOp = ModOp::None;
    int      m_modOpExtra = -1;
    std::vector<ModRow> m_modRows;         // 当前模块的全部字段行
    int      m_openDropdown = -1;          // 打开的下拉菜单行下标（-1 = 无）
    Button   m_modPrevBtn;                 // 上一个模块
    Button   m_modNextBtn;                 // 下一个模块
    Button   m_modDelBtn;                  // 删除当前模块
    Button   m_modAddBtn;                  // 新增模块
    TextRender m_modTitle;                 // 当前模块标题
};
