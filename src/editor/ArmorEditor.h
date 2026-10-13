#pragma once
#include "../ui/Widget.h"
#include "../shipyard/ShipConfigIO.h"
#include <functional>
#include <string>
#include <vector>

// ============================================================
// ArmorEditor — 护甲编辑器（逐层 / 逐段行编辑）
// ============================================================
// 数据流：cfg ←→ 行控件。结构变更（增删层/段）→ rebuild 整组重建；
// 字段提交（Enter / 失焦）→ commitField 只改 cfg + 置 needsPreview，不重建控件（保住焦点）。
// 只持 cfg 借用指针（m_doc，会话文档生命周期内稳定），不拥有文档。
// 预览重建本身由会话统一执行：本编辑器只管置 m_needsPreview，会话轮询消费。
// ============================================================

// ── 行控件：一个字段 = 一个 TextInput，按 (layer, section, kind) 定位 ──
enum class FieldKind : uint8_t {
    LayerMaterial,   // 层：材料（Steel/Tungsten/...）
    LayerThickness,  // 层：厚度 (m)
    SecYStart, SecYEnd, SecWStart, SecWEnd,  // 段：坐标 (m)
    // 段数不编辑：BuildHull 按装配时注入的段长程序推导（已不是配置项）
};
struct FieldKey {
    int layer   = -1;
    int section = -1;            // <0 = 层字段，>=0 = 该层段
    FieldKind kind = FieldKind::LayerMaterial;
};
struct RowInput {
    TextInput box;
    Dropdown  drop;          // 仅 FieldKind::LayerMaterial 行使用
    bool      useDrop = false;
    FieldKey  key;
};

// 延迟结构操作（防按钮回调里 erase 迭代器失效）
enum class PendingOp { None, DeleteLayer, DeleteSection, AddLayer, AddSection };

class ArmorEditor {
public:
    ArmorEditor();

    // 错误提示回调（会话注入：写到共享状态行）
    void setStatus(std::function<void(const std::string&)> cb);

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
    float statusY() const { return m_statusY; }     // 状态行 y（面板内容底部，会话绘制用）

private:
    void refreshReflectBtn();
    void addRow(const FieldKey& key, const std::string& text);
    void layoutArmorEditor();
    std::string fieldString(const FieldKey& key) const;  // cfg 当前值 → 规范字符串
    void commitField(const FieldKey& key);        // 校验并写回 cfg + 置 needsPreview
    void setPending(PendingOp op, int layer, int section);
    void applyPendingOp();          // 延迟执行结构变更（防迭代器失效）
    void toggleSelLayer(int li);

    ShipConfigIO::ShipDocument* m_doc = nullptr;    // 借用指针（会话文档，地址稳定）
    sf::Vector2f m_winSize{};
    std::function<void(const std::string&)> m_setStatus;
    bool m_needsPreview = false;
    float m_statusY = 0.f;

    // ── 行控件 ──
    std::vector<RowInput> m_armorRows;      // 所有字段输入框（层字段 + 段字段）
    std::vector<Button>   m_delLayerBtns;   // 每层：删层
    std::vector<Button>   m_delSectionBtns; // 每段：删点
    std::vector<Button>   m_addSectionBtns; // 每层：＋顶点
    std::vector<TextRender> m_weightLabels;   // 每层：总重量
    std::vector<sf::FloatRect> m_layerRowRects; // 每层行的命中/高亮矩形（layout 时构建）
    // 高亮层集合 = cfg.layers 下标（= 装甲层 id，见 BuildArmorGeometry 按序 AddLayer 不变量）
    std::vector<int> m_selLayers;               // 可多选；预览黄绿提亮 + 左面板行底色
    Button   m_reflectiveBtn;               // 顶部：整船反射开关（REF_on/REF_off，点击取反）
    TextRender m_armorHint;                 // 面板顶部：反射开关定义 + 层/段列格式说明
    Button   m_addLayerBtn;                 // 底部：＋层

    PendingOp m_pendingOp = PendingOp::None;
    int m_pendingLayer = -1;
    int m_pendingSection = -1;
};
