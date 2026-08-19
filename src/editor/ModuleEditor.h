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
// 数据流：cfg ←→ 行控件。每次显示一个模块（Prev/Next 导航）。
// 结构变更（增删模块/弹药槽、角色/引擎类型/流体切换）→ m_modRebuildPending → rebuild 整组重建；
// 字段提交（Enter / 失焦）→ commitModField 只改 cfg + 置 needsPreview，不重建控件。
// 只持 cfg 借用指针（m_doc，会话文档生命周期内稳定），不拥有文档。
// 预览重建由会话统一执行：本编辑器置 m_needsPreview，会话轮询消费。
// ============================================================

enum class ModWidget : uint8_t { Input, EnumBtn, BoolBtn, OpBtn, ReadOnly };
struct ModRow {
    // sf::Text 无默认构造（SFML3 必须带字体）→ 由构造传入共享字体
    explicit ModRow(const sf::Font& font) : label(font), value(font) {}
    ModWidget   widget = ModWidget::Input;
    ModFieldKey key;
    TextInput box;
    Button    btn;
    sf::Text  label;
    sf::Text  value;       // ReadOnly 行的数值
};

// 延迟结构操作（防按钮回调里 erase 迭代器失效）
enum class ModOp { None, AddModule, DelModule, AddGunSlot, DelGunSlot, AddMagSlot, DelMagSlot };

class ModuleEditor {
public:
    ModuleEditor();

    // 错误提示回调（会话注入：写到共享状态行）
    void setStatus(std::function<void(const std::string&)> cb);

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
    sf::Text m_modTitle;                   // 当前模块标题
};
