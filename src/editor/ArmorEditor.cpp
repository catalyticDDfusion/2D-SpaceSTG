#include "ArmorEditor.h"
#include "EditorLayout.h"
#include "ModFields.h"   // materialCount / materialAt（材料下拉单选项）
#include "../core/Utility.h"
#include "../ui/UiTheme.h"
#include "../shipyard/ValueParse.h"
#include "../world/ShipRenderer.h"
#include <algorithm>

// ============================================================
// 护甲层编辑布局常量（左面板 50..430；共享量在 EditorLayout.h）
// ============================================================
namespace {

// 层行列位（相对 kPanelX）：[删层][材料][厚度][外层]
constexpr float kLDelW = 50.f;
constexpr float kLMatX = kPanelX + kLDelW + 6.f;  constexpr float kLMatW = 120.f;
constexpr float kLThkX = kLMatX + kLMatW + 6.f;   constexpr float kLThkW = 70.f;
constexpr float kLOuterX = kLThkX + kLThkW + 6.f; constexpr float kLOuterW = 58.f;

sf::Vector2f layerFieldGeom(int k) {
    switch (k) {
    case 0:  return {kLMatX, kLMatW};
    default: return {kLThkX, kLThkW};
    }
}

}  // namespace

ArmorEditor::ArmorEditor()
{
    m_armorHint.setCharacterSize(12);
    m_armorHint.setLetterSpacing(1.05f);
    m_armorHint.setLineSpacing(1.35f);
    m_armorHint.setColor(sf::Color(237, 239, 242, 105));
    m_armorHint.setText(
        "CANVAS  LMB DRAW / RMB END / X DELETE\n"
        "SHIFT DRAG/ G GRID / M MIRROR\n"
        "MMB PAN / WHEEL ZOOM");
}

void ArmorEditor::setStatus(std::function<void(const std::string&)> cb) {
    m_setStatus = std::move(cb);
}

void ArmorEditor::clear() {
    m_armorRows.clear();
    m_delLayerBtns.clear();
    m_outerLayerBtns.clear();
    m_weightLabels.clear();
    m_layerRowRects.clear();
    m_selLayers.clear();
    m_pendingOp = PendingOp::None;
    m_pendingLayer = -1;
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

    m_reflectiveBtn.setSize(sf::Vector2f(kPanelW, kBoxH));
    m_reflectiveBtn.setTextSize(15);
    m_reflectiveBtn.setGhost(true);
    m_reflectiveBtn.setColors(sf::Color(255, 255, 255, 46), sf::Color(255, 255, 255, 230),
                              sf::Color(255, 255, 255, 160));
    m_reflectiveBtn.setCallback([this]() {
        if (m_onBeforeChange) m_onBeforeChange();
        m_doc->cfg.isReflective = !m_doc->cfg.isReflective;
        refreshReflectBtn();
        m_needsPreview = true;   // 重建装甲几何 → SetReflective(cfg.isReflective) 生效
    });
    refreshReflectBtn();

    for (int li = 0; li < static_cast<int>(layers.size()); ++li) {
        Button del;
        del.setText("DEL");
        del.setTextSize(12);
        del.setSize(sf::Vector2f(kLDelW, kBoxH));
        del.setGhost(true);
        del.setColors(sf::Color(255, 90, 78, 65), sf::Color(255, 90, 78, 220),
                      sf::Color(255, 90, 78, 150));
        del.setCallback([this, li]() { setPending(PendingOp::DeleteLayer, li); });
        m_delLayerBtns.push_back(std::move(del));

        Button outer;
        outer.setTextSize(10);
        outer.setSize(sf::Vector2f(kLOuterW, kBoxH));
        outer.setGhost(true);
        outer.setCallback([this, li]() { setOuterLayer(li); });
        m_outerLayerBtns.push_back(std::move(outer));

        addRow(FieldKey{li, FieldKind::LayerMaterial},
               fieldString(FieldKey{li, FieldKind::LayerMaterial}));
        addRow(FieldKey{li, FieldKind::LayerThickness},
               fieldString(FieldKey{li, FieldKind::LayerThickness}));

        m_weightLabels.emplace_back();
        m_weightLabels.back().setCharacterSize(14);
        m_weightLabels.back().setLetterSpacing(1.05f);
        m_weightLabels.back().setColor(sf::Color(237, 239, 242, 135));
    }

    m_addLayerBtn.setText("+ LAYER");
    m_addLayerBtn.setTextSize(13);
    m_addLayerBtn.setSize(sf::Vector2f(120.f, kBoxH));
    m_addLayerBtn.setGhost(true);
    m_addLayerBtn.setColors(sf::Color(255, 255, 255, 46), sf::Color(255, 255, 255, 230),
                            sf::Color(255, 255, 255, 160));
    m_addLayerBtn.setCallback([this]() { setPending(PendingOp::AddLayer, -1); });

    refreshOuterBtns();
    layoutArmorEditor();
    m_needsPreview = true;

    // 单选：保留旧的活动层（删层时重排下标）；无效则回落到第 0 层。
    m_selLayers.clear();
    const int n = static_cast<int>(layers.size());
    for (int s : prevSel) {
        int idx = s;
        if (deletedLayer >= 0) {
            if (s == deletedLayer) continue;
            if (s > deletedLayer) --idx;
        }
        if (idx >= 0 && idx < n) { m_selLayers.push_back(idx); break; }
    }
    if (m_selLayers.empty() && n > 0) m_selLayers.push_back(0);
}

void ArmorEditor::refreshReflectBtn() {
    if (!m_doc) return;
    m_reflectiveBtn.setText(m_doc->cfg.isReflective ? "REFLECT  ON" : "REFLECT  OFF");
}

void ArmorEditor::refreshOuterBtns() {
    for (size_t i = 0; i < m_outerLayerBtns.size(); ++i) {
        const bool on = m_doc && m_doc->cfg.outerLayer == static_cast<int>(i);
        Button& b = m_outerLayerBtns[i];
        b.setText(on ? "OUTER" : "SET");
        if (on) {
            b.setColors(sf::Color(255, 145, 135, 55), sf::Color(255, 145, 135, 140),
                        sf::Color(255, 145, 135, 190));
            b.setTextColors(sf::Color(255, 145, 135, 245), sf::Color(10, 11, 13, 230));
        } else {
            b.setColors(sf::Color(255, 255, 255, 26), sf::Color(255, 255, 255, 110),
                        sf::Color(255, 255, 255, 150));
            b.setTextColors(sf::Color(237, 239, 242, 150), sf::Color(10, 11, 13, 230));
        }
    }
}

void ArmorEditor::setOuterLayer(int li) {
    if (!m_doc || li < 0 || li >= static_cast<int>(m_doc->cfg.layers.size())) return;
    if (m_onBeforeChange) m_onBeforeChange();
    m_doc->cfg.outerLayer = li;

    // 独立填充轮廓：从该层节点对生成（跨中线/纯中线竖片镜像退化，跳过）。
    HullOutline outline;
    for (const auto& p : m_doc->cfg.layers[li].plates) {
        if (p.a.x == 0.f && p.b.x == 0.f) continue;
        if (p.a.x * p.b.x < 0.f) continue;
        outline.edges.push_back({p.a, p.b});
    }
    m_doc->cfg.hullOutline = std::move(outline);

    refreshOuterBtns();
    m_needsPreview = true;
}

void ArmorEditor::addRow(const FieldKey& key, const std::string& text) {
    RowInput r;
    r.key = key;
    if (key.kind == FieldKind::LayerMaterial) {
        r.useDrop = true;
        std::vector<std::string> opts;
        opts.reserve(materialCount());
        for (int i = 0; i < materialCount(); ++i) opts.push_back(materialAt(i)->name);
        r.drop.setOptions(std::move(opts));
        for (int i = 0; i < materialCount(); ++i)
            if (text == materialAt(i)->name) { r.drop.setIndex(i); break; }
        r.drop.setOnPick([this, key](int idx) {
            const Material* m = materialAt(idx);
            if (m_doc && m && m_doc->cfg.layers[key.layer].material != m) {
                if (m_onBeforeChange) m_onBeforeChange();
                m_doc->cfg.layers[key.layer].material = m;
                m_needsPreview = true;
            }
        });
    } else {
        r.box.setBorderThickness(1.f);
        r.box.setBorderColor(sf::Color(255, 255, 255, 0));   // 透明：不画边框
        r.box.setFillColor(sf::Color(0, 0, 0, 0));           // 透明：不画填充
        r.box.setTextColor(sf::Color(237, 239, 242, 225));
        r.box.setText(text);
        r.box.setSize(sf::Vector2f(48.f, kBoxH));   // 实际尺寸/位置在 layoutArmorEditor 按 key 覆盖
        r.box.setOnConfirm([this, key]() { commitField(key); });
        r.box.setOnBlur([this, key]() { commitField(key); });
    }
    m_armorRows.push_back(std::move(r));
}

// 按 (layer, kind) 把每个控件摆到面板上；尺寸也按字段类型定。
// 列序必须与 addRow 创建顺序一致：每层 2 字段（材料、厚度）。
void ArmorEditor::layoutArmorEditor() {
    if (!m_doc) return;
    const auto& layers = m_doc->cfg.layers;
    m_layerRowRects.clear();

    m_reflectiveBtn.setPosition({kPanelX, kEditorTop});
    m_armorHint.setPosition({kPanelX + 4.f, kEditorTop + kBoxH + kRowGap});
    const float hintH = m_armorHint.getLocalBounds().size.y + 4.f;
    float y = kEditorTop + kBoxH + kRowGap + hintH + 6.f;
    size_t rowIdx = 0, delBtn = 0, outerBtn = 0, wgtIdx = 0;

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
        m_layerRowRects.push_back(sf::FloatRect(sf::Vector2f(kPanelX, y),
                                                sf::Vector2f(kPanelW, kBoxH)));
        if (delBtn < m_delLayerBtns.size()) m_delLayerBtns[delBtn].setPosition({kPanelX, y});
        ++delBtn;
        if (outerBtn < m_outerLayerBtns.size())
            m_outerLayerBtns[outerBtn].setPosition({kLOuterX, y});
        ++outerBtn;
        for (int k = 0; k < 2; ++k) placeBox(rowIdx++, layerFieldGeom(k));
        y += kBoxH + kRowGap;

        if (wgtIdx < m_weightLabels.size())
            m_weightLabels[wgtIdx].setPosition({kPanelX + 4.f, y});
        ++wgtIdx;
        y += kWeightH;
    }

    m_addLayerBtn.setPosition({kPanelX, y});
    y += kBoxH + 8.f;
    if (m_winSize.y > 100.f) {
        const float maxY = m_winSize.y - 100.f;
        if (y > maxY) y = maxY;
    }
    m_statusY = y;
}

void ArmorEditor::updateWeightLabels(const ShipConfigIO::ShipDocument& doc,
                                     const std::vector<ArmorPlate>& plates) {
    const auto& layers = doc.cfg.layers;
    std::vector<float> layerMass(layers.size(), 0.f);
    for (const auto& p : plates) {
        if (p.moduleId >= 0) continue;
        if (p.layerId < 0 || p.layerId >= static_cast<int>(layerMass.size())) continue;
        layerMass[static_cast<size_t>(p.layerId)] += ArmorPlateMassKg(p);
    }
    for (size_t i = 0; i < layers.size() && i < m_weightLabels.size(); ++i)
        m_weightLabels[i].setText("MASS " + ValueParse::formatFloat(layerMass[i]) + " kg");
}

void ArmorEditor::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    if (!m_doc) return;

    m_reflectiveBtn.handleEvent(event, window);
    for (auto& b : m_delLayerBtns) b.handleEvent(event, window);
    for (auto& b : m_outerLayerBtns) b.handleEvent(event, window);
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
    if (!dropOpen) {
        if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (mb->button == sf::Mouse::Button::Left) {
                const sf::Vector2f p(static_cast<float>(mb->position.x),
                                     static_cast<float>(mb->position.y));
                for (int li = 0; li < static_cast<int>(m_layerRowRects.size()); ++li)
                    if (m_layerRowRects[li].contains(p)) { selectLayer(li); break; }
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
    m_reflectiveBtn.render(window);
    m_armorHint.draw(window);
    for (int li : m_selLayers) {
        if (li < 0 || li >= static_cast<int>(m_layerRowRects.size())) continue;
        const sf::FloatRect& r = m_layerRowRects[li];
        sf::RectangleShape hl(sf::Vector2f(r.size.x, r.size.y));
        hl.setPosition(sf::Vector2f(r.position.x, r.position.y));
        hl.setFillColor(sf::Color(255, 145, 135, 18));
        window.draw(hl);
        UiTheme::drawVLine(window, r.position.x + 2.f, r.position.y + 4.f,
                           r.position.y + r.size.y - 4.f, sf::Color(255, 145, 135, 230), 2.f);
    }
    for (auto& t : m_weightLabels) t.draw(window);
    for (auto& b : m_delLayerBtns) b.render(window);
    for (auto& b : m_outerLayerBtns) b.render(window);
    m_addLayerBtn.render(window);
    for (auto& r : m_armorRows) {
        if (r.useDrop) r.drop.render(window);
        else           r.box.render(window);
    }
    for (const auto& r : m_layerRowRects)
        UiTheme::drawHLine(window, r.position.x, r.position.x + r.size.x,
                           r.position.y + r.size.y + 2.f, sf::Color(255, 255, 255, 18), 1.f);
    for (auto& r : m_armorRows)
        if (r.useDrop) r.drop.renderMenu(window);
}

void ArmorEditor::layout(sf::Vector2f winSize) {
    m_winSize = winSize;
    layoutArmorEditor();
}

std::string ArmorEditor::fieldString(const FieldKey& key) const {
    if (!m_doc) return "";
    const auto& layers = m_doc->cfg.layers;
    if (key.layer < 0 || key.layer >= static_cast<int>(layers.size())) return "";
    const HullLayerDef& L = layers[key.layer];

    switch (key.kind) {
    case FieldKind::LayerMaterial:  return materialNameStr(L.material);
    case FieldKind::LayerThickness: return ValueParse::formatFixed(L.thickness_m, 3);
    default: return "";
    }
}

void ArmorEditor::commitField(const FieldKey& key) {
    if (!m_doc) return;
    const auto& layers = m_doc->cfg.layers;
    if (key.layer < 0 || key.layer >= static_cast<int>(layers.size())) return;

    // 定位输入框
    RowInput* row = nullptr;
    for (auto& r : m_armorRows)
        if (r.key.layer == key.layer && r.key.kind == key.kind) { row = &r; break; }
    if (!row) return;
    const std::string text = row->box.getText();

    bool ok = true;
    std::string err;
    HullLayerDef& L = m_doc->cfg.layers[key.layer];

    switch (key.kind) {
    case FieldKind::LayerThickness: {
        float v;
        if (!ValueParse::parseFloat(text, v)) { ok = false; err = "invalid thickness"; }
        else {
            const float nv = std::max(0.f, v);
            if (nv != L.thickness_m) {
                if (m_onBeforeChange) m_onBeforeChange();
                L.thickness_m = nv;
            }
        }
        break;
    }
    default: ok = false; break;
    }

    if (!ok) {
        if (m_setStatus) m_setStatus(err);
        row->box.setText(fieldString(key));      // 还原为 cfg 当前值
        return;
    }

    if (m_setStatus) m_setStatus("");
    row->box.setText(fieldString(key));          // 规范化显示
    m_needsPreview = true;
}

void ArmorEditor::setPending(PendingOp op, int layer) {
    m_pendingOp = op;
    m_pendingLayer = layer;
}

// 结构变更统一在此执行（handleEvent 尾部调用，防按钮回调里 erase 迭代器失效）
void ArmorEditor::applyPendingOp() {
    if (m_pendingOp == PendingOp::None) return;
    const PendingOp op = m_pendingOp;
    const int li = m_pendingLayer;
    m_pendingOp = PendingOp::None;
    m_pendingLayer = -1;
    if (!m_doc) return;

    auto& layers = m_doc->cfg.layers;
    switch (op) {
    case PendingOp::DeleteLayer:
        if (li >= 0 && li < static_cast<int>(layers.size())) {
            if (m_onBeforeChange) m_onBeforeChange();
            if (m_doc->cfg.outerLayer == li) m_doc->cfg.outerLayer = -1;
            else if (m_doc->cfg.outerLayer > li) --m_doc->cfg.outerLayer;
            layers.erase(layers.begin() + li);
            rebuild(*m_doc, m_winSize, li);   // 传被删层号 → 高亮下标重排
        }
        break;
    case PendingOp::AddLayer: {
        if (m_onBeforeChange) m_onBeforeChange();
        HullLayerDef d;
        d.material = &Materials::STEEL;
        d.thickness_m = 0.1f;
        layers.push_back(std::move(d));
        m_selLayers = {static_cast<int>(layers.size()) - 1};   // 新层 = 当前绘制层
        rebuild(*m_doc, m_winSize);
        break;
    }
    default:
        break;
    }
}

void ArmorEditor::selectLayer(int li) {
    // 点选层行 = 设为当前绘制层（单选）。仅记录选中，不改 cfg。
    m_selLayers.clear();
    m_selLayers.push_back(li);
}

void ArmorEditor::commitFocused() {
    for (auto& r : m_armorRows)
        if (!r.useDrop && r.box.isFocused()) r.box.setFocused(false);
}

bool ArmorEditor::isEditingText() const {
    for (const auto& r : m_armorRows) {
        if (r.useDrop) { if (r.drop.isOpen()) return true; }
        else if (r.box.isFocused()) return true;
    }
    return false;
}
