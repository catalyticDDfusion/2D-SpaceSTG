#pragma once
#include "../ui/Widget.h"
#include "../shipyard/ShipConfigIO.h"
#include <functional>
#include <string>
#include <utility>
#include <vector>

// ============================================================
// ArmorEditor — 护甲层编辑（材料 / 厚度 / 每层质量）
// ============================================================
// 甲片本身由画布编辑（见下一步的 EditorCanvas）；本面板只负责"层"这一级：
//   增删层、材料、厚度、整船反射开关、每层质量、层高亮。
// 数据流：cfg ←→ 行控件。结构变更（增删层）→ rebuild；
// 字段提交（Enter / 失焦）→ commitField 只改 cfg + 置 needsPreview。
// 只持 cfg 借用指针（m_doc，会话文档生命周期内稳定），不拥有文档。
// ============================================================

// ── 行控件：一个字段 = 一个 TextInput，按 (layer, kind) 定位 ──
enum class FieldKind : uint8_t {
    LayerMaterial,   // 层：材料（Steel/Tungsten/...）
    LayerThickness,  // 层：厚度 (m)
};
struct FieldKey {
    int layer = -1;
    FieldKind kind = FieldKind::LayerMaterial;
};
struct RowInput {
    TextInput box;
    Dropdown  drop;          // 仅 FieldKind::LayerMaterial 行使用
    bool      useDrop = false;
    FieldKey  key;
};

// 延迟结构操作（防按钮回调里 erase 迭代器失效）
enum class PendingOp { None, DeleteLayer, AddLayer };

class ArmorEditor {
public:
    ArmorEditor();

    void setStatus(std::function<void(const std::string&)> cb);
    // 撤回钩子：任何会改 cfg 的操作在写入前调用（会话保存单槽快照）。
    void setOnBeforeChange(std::function<void()> cb) { m_onBeforeChange = std::move(cb); }

    void clear();                                   // 清空全部行控件（Open 重新选船时）
    void clearSelection();                          // 清空层高亮（加载新舰船前）
    void rebuild(ShipConfigIO::ShipDocument& doc, sf::Vector2f winSize,
                 int deletedLayer = -1);           // cfg → 重建行控件 + 布局 + 置 needsPreview
    void handleEvent(const sf::Event& event, sf::RenderWindow& window);
    void layout(sf::Vector2f winSize);              // 按窗口尺寸重排（resize 用）
    void render(sf::RenderWindow& window);

    // 会话重建预览后刷新。每层质量 = 预览甲片按 layerId 求和（与运行时 ArmorPlateMassKg 同口径）
    void updateWeightLabels(const ShipConfigIO::ShipDocument& doc,
                            const std::vector<ArmorPlate>& plates);
    bool consumeNeedsPreview();                     // 会话在事件尾部轮询
    const std::vector<int>& selectedLayers() const { return m_selLayers; }  // 预览高亮
    int  activeLayer() const { return m_selLayers.empty() ? -1 : m_selLayers.back(); }
    void commitFocused();                           // 失焦提交（切页前调用）
    bool isEditingText() const;                     // 画布按键门控
    float statusY() const { return m_statusY; }     // 状态行 y（面板内容底部，会话绘制用）

private:
    void refreshReflectBtn();
    void refreshOuterBtns();                       // 外层按钮：选中态高亮
    void setOuterLayer(int li);                    // 玩家指定船体填充外层
    void addRow(const FieldKey& key, const std::string& text);
    void layoutArmorEditor();
    std::string fieldString(const FieldKey& key) const;  // cfg 当前值 → 规范字符串
    void commitField(const FieldKey& key);        // 校验并写回 cfg + 置 needsPreview
    void setPending(PendingOp op, int layer);
    void applyPendingOp();          // 延迟执行结构变更（防迭代器失效）
    void selectLayer(int li);       // 单选 = 当前绘制层（同时用于预览高亮）

    ShipConfigIO::ShipDocument* m_doc = nullptr;    // 借用指针（会话文档，地址稳定）
    sf::Vector2f m_winSize{};
    std::function<void(const std::string&)> m_setStatus;
    std::function<void()> m_onBeforeChange;
    bool m_needsPreview = false;
    float m_statusY = 0.f;

    std::vector<RowInput> m_armorRows;      // 所有字段输入框（每层 2 行）
    std::vector<Button>   m_delLayerBtns;   // 每层：删层
    std::vector<Button>   m_outerLayerBtns; // 每层：设为船体填充外层
    std::vector<TextRender> m_weightLabels;   // 每层：总重量
    std::vector<sf::FloatRect> m_layerRowRects; // 每层行的命中/高亮矩形（layout 时构建）
    // 高亮层集合 = cfg.layers 下标（= 装甲层 id，见 BuildArmorGeometry 按序 AddLayer 不变量）
    std::vector<int> m_selLayers;               // 可多选；预览黄绿提亮 + 左面板行底色
    Button   m_reflectiveBtn;               // 顶部：整船反射开关（REF_on/REF_off，点击取反）
    TextRender m_armorHint;                 // 面板顶部：反射开关定义 + 层列格式说明
    Button   m_addLayerBtn;                 // 底部：＋层

    PendingOp m_pendingOp = PendingOp::None;
    int m_pendingLayer = -1;
};
