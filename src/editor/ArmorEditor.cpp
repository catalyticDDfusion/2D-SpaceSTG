#include "ArmorEditor.h"
#include "EditorLayout.h"
#include "ModFields.h"   // materialCount / materialAt（材料下拉单选项）
#include "../core/Utility.h"
#include "../shipyard/ValueParse.h"
#include "../world/ShipRenderer.h"
#include <algorithm>

// ============================================================
// 护甲编辑器布局常量（左面板 50..430；共享量在 EditorLayout.h）
// ============================================================
namespace {

// 层行列位（相对 kPanelX）：[删层][材料][厚度]
constexpr float kLDelW = 50.f;
constexpr float kLMatX = kPanelX + kLDelW + 6.f;  constexpr float kLMatW = 80.f;
constexpr float kLThkX = kLMatX + kLMatW + 6.f;   constexpr float kLThkW = 60.f;

// 段行列位（缩进）：[删点][yStart][yEnd][wStart][wEnd]  （段数程序推导，不编辑）
constexpr float kIndent = 16.f;
constexpr float kSDelX  = kPanelX + kIndent;   constexpr float kSDelW = 50.f;
constexpr float kS0X    = kSDelX + kSDelW + 6.f;  constexpr float kSW = 48.f;
constexpr float kS1X    = kS0X + kSW + 6.f;
constexpr float kS2X    = kS1X + kSW + 6.f;
constexpr float kS3X    = kS2X + kSW + 6.f;

// 层字段几何（k=0 材料 / 1 厚度）→ (左x, 宽)
sf::Vector2f layerFieldGeom(int k) {
    switch (k) {
    case 0:  return {kLMatX, kLMatW};
    default: return {kLThkX, kLThkW};
    }
}
// 段字段几何（k=0..3 yStart/yEnd/wStart/wEnd）→ (左x, 宽)
sf::Vector2f sectionFieldGeom(int k) {
    switch (k) {
    case 0:  return {kS0X, kSW};
    case 1:  return {kS1X, kSW};
    case 2:  return {kS2X, kSW};
    default: return {kS3X, kSW};
    }
}

// 新建层/段的默认几何（AddLayer / AddSection 共用）
constexpr HullSection kDefaultSection{ -10.f, 10.f, 8.f, 8.f };

}  // namespace

ArmorEditor::ArmorEditor()
{
    // 护甲编辑器提示（面板顶部：反射开关定义 + 层/段行格式说明）
    m_armorHint.setCharacterSize(15);
    m_armorHint.setColor(sf::Color(130, 145, 170, 255));
    m_armorHint.setText(
        "Reflective: ON = whole-ship thermal-radiation 99% reduction\n"
        "Layer:   Del | material | thickness    (click row = highlight)\n"
        "Segment: Del | yStart yEnd wStart wEnd   (segment count auto)");
}

void ArmorEditor::setStatus(std::function<void(const std::string&)> cb) {
    m_setStatus = std::move(cb);
}

void ArmorEditor::clear() {
    m_armorRows.clear();
    m_delLayerBtns.clear();
    m_delSectionBtns.clear();
    m_addSectionBtns.clear();
    m_weightLabels.clear();
    m_layerRowRects.clear();
    m_selLayers.clear();
    m_pendingOp = PendingOp::None;
}

void ArmorEditor::clearSelection() {
    m_selLayers.clear();
}

// cfg → 重建全部行控件 + 布局（结构变更后调用；deletedLayer ≥ 0 时重排高亮下标）。
// 不重建预览几何 —— 只置 m_needsPreview，由会话在事件尾部统一重建。
void ArmorEditor::rebuild(ShipConfigIO::ShipDocument& doc, sf::Vector2f winSize, int deletedLayer) {
    std::vector<int> prevSel = m_selLayers;   // 结构变更保留高亮（删层时重排下标）
    clear();
    m_doc = &doc;
    m_winSize = winSize;

    auto& layers = m_doc->cfg.layers;

    // ── 整船反射开关（REF_on/REF_off；对所有层生效，点击取反 → 预览重建生效）──
    m_reflectiveBtn.setSize(sf::Vector2f(kPanelW, kBoxH));
    m_reflectiveBtn.setColors(sf::Color(28, 78, 84, 220), sf::Color(44, 116, 124, 240),
                              sf::Color(18, 52, 56, 255));
    m_reflectiveBtn.setCallback([this]() {
        m_doc->cfg.isReflective = !m_doc->cfg.isReflective;
        refreshReflectBtn();
        m_needsPreview = true;   // 重建装甲几何 → SetReflective(cfg.isReflective) 生效
    });
    refreshReflectBtn();

    for (int li = 0; li < static_cast<int>(layers.size()); ++li) {
        const auto& L = layers[li];

        // ── 删层按钮 ──
        Button del;
        del.setText("Del");
        del.setSize(sf::Vector2f(kLDelW, kBoxH));
        del.setColors(sf::Color(90, 40, 40, 220), sf::Color(140, 55, 55, 240),
                      sf::Color(60, 26, 26, 255));
        del.setCallback([this, li]() { setPending(PendingOp::DeleteLayer, li, -1); });
        m_delLayerBtns.push_back(std::move(del));

        // ── 层字段：材料 / 厚度（初始值统一走 fieldString，保证与提交后规范化一致）──
        addRow(FieldKey{li, -1, FieldKind::LayerMaterial},
               fieldString({li, -1, FieldKind::LayerMaterial}));
        addRow(FieldKey{li, -1, FieldKind::LayerThickness},
               fieldString({li, -1, FieldKind::LayerThickness}));

        // ── 重量标签（会话 rebuildPreview 后刷新数值）──
        m_weightLabels.emplace_back();
        m_weightLabels.back().setCharacterSize(18);
        m_weightLabels.back().setColor(sf::Color(190, 210, 235, 255));

        // ── 段行：删点按钮 + 4 字段 ──
        for (int si = 0; si < static_cast<int>(L.hullSections.size()); ++si) {
            const auto& s = L.hullSections[si];

            Button ds;
            ds.setText("Del");
            ds.setSize(sf::Vector2f(kSDelW, kBoxH));
            ds.setColors(sf::Color(90, 40, 40, 220), sf::Color(140, 55, 55, 240),
                         sf::Color(60, 26, 26, 255));
            ds.setCallback([this, li, si]() { setPending(PendingOp::DeleteSection, li, si); });
            m_delSectionBtns.push_back(std::move(ds));

            addRow(FieldKey{li, si, FieldKind::SecYStart},   fieldString({li, si, FieldKind::SecYStart}));
            addRow(FieldKey{li, si, FieldKind::SecYEnd},     fieldString({li, si, FieldKind::SecYEnd}));
            addRow(FieldKey{li, si, FieldKind::SecWStart},   fieldString({li, si, FieldKind::SecWStart}));
            addRow(FieldKey{li, si, FieldKind::SecWEnd},     fieldString({li, si, FieldKind::SecWEnd}));
            // 段数不编辑：BuildHull 按装配时注入的段长程序推导（已不是配置项）
        }

        // ── 加顶点按钮（该层段列表末尾）──
        Button as;
        as.setText("+Vert");
        as.setSize(sf::Vector2f(84.f, kBoxH));
        as.setColors(sf::Color(50, 80, 110, 220), sf::Color(70, 110, 150, 240),
                     sf::Color(34, 54, 78, 255));
        as.setCallback([this, li]() { setPending(PendingOp::AddSection, li, -1); });
        m_addSectionBtns.push_back(std::move(as));
    }

    // ── 底部：加层按钮 ──
    m_addLayerBtn.setText("+Layer");
    m_addLayerBtn.setSize(sf::Vector2f(120.f, kBoxH));
    m_addLayerBtn.setColors(sf::Color(50, 80, 110, 220), sf::Color(70, 110, 150, 240),
                            sf::Color(34, 54, 78, 255));
    m_addLayerBtn.setCallback([this]() { setPending(PendingOp::AddLayer, -1, -1); });

    layoutArmorEditor();
    m_needsPreview = true;

    // 恢复高亮：删层后下标重排（=deletedLayer 移除，>deletedLayer 减一）；
    // 其余按新层数钳制（加段/加层层序不变，选中原样保留）。
    m_selLayers.clear();
    const int n = static_cast<int>(layers.size());
    for (int s : prevSel) {
        int idx = s;
        if (deletedLayer >= 0) {
            if (s == deletedLayer) continue;
            if (s > deletedLayer) --idx;
        }
        if (idx >= 0 && idx < n) m_selLayers.push_back(idx);
    }
}

// 整船反射开关按钮文字：跟随 cfg.isReflective（REF_on / REF_off）
void ArmorEditor::refreshReflectBtn() {
    if (!m_doc) return;
    m_reflectiveBtn.setText(m_doc->cfg.isReflective
                                ? "REF_on"
                                : "REF_off");
}

void ArmorEditor::addRow(const FieldKey& key, const std::string& text) {
    RowInput r;
    r.key = key;
    if (key.kind == FieldKind::LayerMaterial) {
        // 材料行 → 下拉单（选项单一来源 = ModFields 材料表）
        r.useDrop = true;
        std::vector<std::string> opts;
        opts.reserve(materialCount());
        for (int i = 0; i < materialCount(); ++i) opts.push_back(materialAt(i)->name);
        r.drop.setOptions(std::move(opts));
        for (int i = 0; i < materialCount(); ++i)
            if (text == materialAt(i)->name) { r.drop.setIndex(i); break; }
        r.drop.setOnPick([this, key](int idx) {
            const Material* m = materialAt(idx);
            if (m_doc && m) { m_doc->cfg.layers[key.layer].material = m; m_needsPreview = true; }
        });
    } else {
        r.box.setBorderThickness(1.f);
        r.box.setBorderColor(sf::Color(100, 120, 150, 0));   // 透明：不画边框
        r.box.setFillColor(sf::Color(14, 18, 28, 0));        // 透明：不画填充
        r.box.setTextColor(sf::Color(225, 230, 240, 255));
        r.box.setText(text);
        r.box.setSize(sf::Vector2f(48.f, kBoxH));   // 实际尺寸/位置在 layoutArmorEditor 按 key 覆盖
        r.box.setOnConfirm([this, key]() { commitField(key); });
        r.box.setOnBlur([this, key]() { commitField(key); });
    }
    m_armorRows.push_back(std::move(r));
}

// 按 (layer, section, kind) 把每个控件摆到面板上；尺寸也按字段类型定。
// 列序必须与 addRow 创建顺序一致：层 2 字段 → 每段 4 字段。
void ArmorEditor::layoutArmorEditor() {
    if (!m_doc) return;
    const auto& layers = m_doc->cfg.layers;
    m_layerRowRects.clear();

    // ── 整船反射开关（固定面板顶部），下方空出提示文字区说明开关与列格式，
    //    层内容从提示块之后排起 ──
    m_reflectiveBtn.setPosition({kPanelX, kEditorTop});
    m_armorHint.setPosition({kPanelX + 4.f, kEditorTop + kBoxH + kRowGap});
    const float hintH = m_armorHint.getLocalBounds().size.y + 4.f;
    float y = kEditorTop + kBoxH + kRowGap + hintH + 6.f;
    size_t rowIdx = 0, secBtn = 0, addSecBtn = 0, delBtn = 0, wgtIdx = 0;

    auto placeBox = [&](size_t ri, sf::Vector2f geom) {
        if (ri >= m_armorRows.size()) return;
        RowInput& r = m_armorRows[ri];
        if (r.useDrop) {
            r.drop.setSize(sf::Vector2f(geom.y, kBoxH));
            r.drop.setPosition(sf::Vector2f(geom.x, y));
        } else {
            r.box.setSize(sf::Vector2f(geom.y, kBoxH));
            r.box.setCenter(sf::Vector2f(geom.x + geom.y * 0.5f, y + kBoxH * 0.5f));
        }
    };

    for (int li = 0; li < static_cast<int>(layers.size()); ++li) {
        const auto& L = layers[li];

        // ── 层行（y 固定本行）──
        m_layerRowRects.push_back(sf::FloatRect(sf::Vector2f(kPanelX, y),
                                                sf::Vector2f(kPanelW, kBoxH)));
        if (delBtn  < m_delLayerBtns.size())  m_delLayerBtns[delBtn].setPosition({kPanelX, y});
        ++delBtn;
        for (int k = 0; k < 2; ++k) placeBox(rowIdx++, layerFieldGeom(k));
        y += kBoxH + kRowGap;

        // ── 重量标签 ──
        if (wgtIdx < m_weightLabels.size())
            m_weightLabels[wgtIdx].setPosition({kPanelX + 4.f, y});
        ++wgtIdx;
        y += kWeightH;

        // ── 段行 ──
        for (int si = 0; si < static_cast<int>(L.hullSections.size()); ++si) {
            if (secBtn < m_delSectionBtns.size())
                m_delSectionBtns[secBtn].setPosition({kSDelX, y});
            ++secBtn;
            for (int k = 0; k < 4; ++k) placeBox(rowIdx++, sectionFieldGeom(k));
            y += kBoxH + kRowGap;
        }

        // ── 加顶点按钮 ──
        if (addSecBtn < m_addSectionBtns.size())
            m_addSectionBtns[addSecBtn].setPosition({kSDelX, y});
        ++addSecBtn;
        y += kBoxH + 10.f;
    }

    // ── 底部：加层按钮 + 状态 ──
    m_addLayerBtn.setPosition({kPanelX, y});
    y += kBoxH + 8.f;
    // 状态行不越过 Back 按钮（长舰列表触底时钳制）
    if (m_winSize.y > 100.f) {
        const float maxY = m_winSize.y - 96.f;
        if (y > maxY) y = maxY;
    }
    m_statusY = y;
}

void ArmorEditor::updateWeightLabels(const ShipConfigIO::ShipDocument& doc,
                                     const std::vector<ArmorPlate>& plates) {
    const auto& layers = doc.cfg.layers;
    // 每层质量 = 该层船壳甲片质量之和（唯一实现见 ArmorPlateMassKg）——
    // 模块甲片不计（运行时也不计），层 id = cfg.layers 下标（= 甲片 layerId 不变量）。
    std::vector<float> layerMass(layers.size(), 0.f);
    for (const auto& p : plates) {
        if (p.moduleId >= 0) continue;
        if (p.layerId < 0 || p.layerId >= static_cast<int>(layerMass.size())) continue;
        layerMass[static_cast<size_t>(p.layerId)] += ArmorPlateMassKg(p);
    }
    for (size_t i = 0; i < layers.size() && i < m_weightLabels.size(); ++i)
        m_weightLabels[i].setText("Mass " + ValueParse::formatFloat(layerMass[i]) + " kg");
}

void ArmorEditor::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    if (!m_doc) return;

    m_reflectiveBtn.handleEvent(event, window);
    for (auto& b : m_delLayerBtns)    b.handleEvent(event, window);
    for (auto& b : m_addSectionBtns)  b.handleEvent(event, window);
    for (auto& b : m_delSectionBtns)  b.handleEvent(event, window);
    m_addLayerBtn.handleEvent(event, window);
    bool dropOpen = false;
    for (auto& r : m_armorRows) {
        if (r.useDrop) {
            r.drop.handleEvent(event, window);
            if (r.drop.isOpen()) dropOpen = true;
        } else {
            r.box.handleEvent(event, window);
        }
    }
    // 点选层行 → 预览高亮该层（下拉菜单打开时让位给菜单，避免穿透）
    if (!dropOpen) {
        if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (mb->button == sf::Mouse::Button::Left) {
                const sf::Vector2f p(static_cast<float>(mb->position.x),
                                     static_cast<float>(mb->position.y));
                for (int li = 0; li < static_cast<int>(m_layerRowRects.size()); ++li)
                    if (m_layerRowRects[li].contains(p)) { toggleSelLayer(li); break; }
            }
        }
    }
    applyPendingOp();
}

bool ArmorEditor::consumeNeedsPreview() {
    const bool d = m_needsPreview;
    m_needsPreview = false;
    return d;
}

void ArmorEditor::render(sf::RenderWindow& window) {
    // 整船反射开关 + 说明文字（面板顶部，先于层内容绘制）
    m_reflectiveBtn.render(window);
    m_armorHint.draw(window);
    // 选中层行高亮底（可多层；先于行控件绘制，输入框透明底透出底色）
    for (int li : m_selLayers) {
        if (li < 0 || li >= static_cast<int>(m_layerRowRects.size())) continue;
        const sf::FloatRect& r = m_layerRowRects[li];
        sf::RectangleShape hl(sf::Vector2f(r.size.x, r.size.y));
        hl.setPosition(sf::Vector2f(r.position.x, r.position.y));
        // 行底色调暗（≈55%）并降 alpha，避免盖过文字；黄绿基色与预览提亮同源
        const sf::Color hr = ShipRenderer::highlightColor();
        hl.setFillColor(sf::Color(hr.r * 55 / 100, hr.g * 55 / 100, hr.b * 55 / 100, 95));
        window.draw(hl);
    }
    for (auto& t : m_weightLabels) t.draw(window);
    for (auto& b : m_delLayerBtns)   b.render(window);
    for (auto& b : m_addSectionBtns) b.render(window);
    for (auto& b : m_delSectionBtns) b.render(window);
    m_addLayerBtn.render(window);
    for (auto& r : m_armorRows) {
        if (r.useDrop) r.drop.render(window);
        else           r.box.render(window);
    }
    // 下拉菜单最后绘制（置顶）
    for (auto& r : m_armorRows)
        if (r.useDrop) r.drop.renderMenu(window);
}

void ArmorEditor::layout(sf::Vector2f winSize) {
    m_winSize = winSize;
    layoutArmorEditor();
}

// cfg 当前值 → 规范字符串（提交成功后回写输入框 / 失败后还原用）
std::string ArmorEditor::fieldString(const FieldKey& key) const {
    if (!m_doc) return "";
    const auto& layers = m_doc->cfg.layers;
    if (key.layer < 0 || key.layer >= static_cast<int>(layers.size())) return "";
    const HullLayerDef& L = layers[key.layer];

    if (key.section < 0) {
        switch (key.kind) {
        case FieldKind::LayerMaterial:  return materialNameStr(L.material);
        case FieldKind::LayerThickness: return ValueParse::formatFixed(L.thickness_m, 3);
        default: return "";
        }
    }
    const auto& secs = L.hullSections;
    if (key.section >= static_cast<int>(secs.size())) return "";
    const HullSection& s = secs[key.section];
    switch (key.kind) {
    case FieldKind::SecYStart:   return ValueParse::formatFloat(s.yStart);
    case FieldKind::SecYEnd:     return ValueParse::formatFloat(s.yEnd);
    case FieldKind::SecWStart:   return ValueParse::formatFloat(s.wStart);
    case FieldKind::SecWEnd:     return ValueParse::formatFloat(s.wEnd);
    default: return "";
    }
}

// 校验输入 → 写回 cfg → 置 needsPreview；失败则提示并把框还原为 cfg 当前值
void ArmorEditor::commitField(const FieldKey& key) {
    if (!m_doc) return;
    const auto& layers = m_doc->cfg.layers;
    if (key.layer < 0 || key.layer >= static_cast<int>(layers.size())) return;
    if (key.section >= static_cast<int>(layers[key.layer].hullSections.size())) return;

    // 定位输入框
    RowInput* row = nullptr;
    for (auto& r : m_armorRows)
        if (r.key.layer == key.layer && r.key.section == key.section && r.key.kind == key.kind) {
            row = &r; break;
        }
    if (!row) return;
    const std::string text = row->box.getText();

    bool ok = true;
    std::string err;
    HullLayerDef& L = m_doc->cfg.layers[key.layer];

    if (key.section < 0) {
        switch (key.kind) {
        case FieldKind::LayerThickness: {
            float v;
            if (!ValueParse::parseFloat(text, v)) { ok = false; err = "invalid thickness"; }
            else L.thickness_m = std::max(0.f, v);
            break;
        }
        default: ok = false;
        }
    } else {
        HullSection& s = L.hullSections[key.section];
        const auto setF = [&](float& dst, const std::string& val, const char* name) {
            float v;
            if (!ValueParse::parseFloat(val, v)) { ok = false; err = std::string("invalid ") + name; }
            else dst = v;
        };
        switch (key.kind) {
        case FieldKind::SecYStart:   setF(s.yStart, text, "yStart");   break;
        case FieldKind::SecYEnd:     setF(s.yEnd,   text, "yEnd");     break;
        case FieldKind::SecWStart:   setF(s.wStart, text, "wStart");   break;
        case FieldKind::SecWEnd:     setF(s.wEnd,   text, "wEnd");     break;
        default: ok = false;
        }
    }

    if (!ok) {
        if (m_setStatus) m_setStatus(err);
        row->box.setText(fieldString(key));      // 还原为 cfg 当前值
        return;
    }

    if (m_setStatus) m_setStatus("");
    row->box.setText(fieldString(key));          // 规范化显示（%.9g 无损格式）
    m_needsPreview = true;
}

void ArmorEditor::setPending(PendingOp op, int layer, int section) {
    m_pendingOp = op;
    m_pendingLayer = layer;
    m_pendingSection = section;
}

// 结构变更统一在此执行（handleEvent 尾部调用，防按钮回调里 erase 迭代器失效）
void ArmorEditor::applyPendingOp() {
    if (m_pendingOp == PendingOp::None) return;
    const PendingOp op = m_pendingOp;
    const int li = m_pendingLayer, si = m_pendingSection;
    m_pendingOp = PendingOp::None;
    if (!m_doc) return;

    auto& layers = m_doc->cfg.layers;
    switch (op) {
    case PendingOp::DeleteLayer:
        if (li >= 0 && li < static_cast<int>(layers.size())) {
            layers.erase(layers.begin() + li);
            rebuild(*m_doc, m_winSize, li);   // 传被删层号 → 高亮下标重排
        }
        break;
    case PendingOp::DeleteSection:
        if (li >= 0 && li < static_cast<int>(layers.size()) &&
            si >= 0 && si < static_cast<int>(layers[li].hullSections.size())) {
            layers[li].hullSections.erase(layers[li].hullSections.begin() + si);
            rebuild(*m_doc, m_winSize);
        }
        break;
    case PendingOp::AddLayer: {
        HullLayerDef d;
        d.material = &Materials::STEEL;
        d.thickness_m = 0.1f;
        d.hullSections.push_back(kDefaultSection);
        layers.push_back(std::move(d));
        rebuild(*m_doc, m_winSize);
        break;
    }
    case PendingOp::AddSection:
        if (li >= 0 && li < static_cast<int>(layers.size())) {
            const auto& secs = layers[li].hullSections;
            // 有段则复制最后一段（便于连续建模），无段用默认
            HullSection s = secs.empty() ? kDefaultSection : secs.back();
            layers[li].hullSections.push_back(s);
            rebuild(*m_doc, m_winSize);
        }
        break;
    default:
        break;
    }
}

void ArmorEditor::toggleSelLayer(int li) {
    // 点选层行 → 切换该层高亮：在集合则移除，不在则加入（可多选）。
    // 仅记录选中（视觉消费在 render 左面板底 + 预览 draw 参数），不改 cfg。
    auto it = std::find(m_selLayers.begin(), m_selLayers.end(), li);
    if (it != m_selLayers.end()) m_selLayers.erase(it);
    else m_selLayers.push_back(li);
}
