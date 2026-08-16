#include "EditorState.h"
#include "Utility.h"
#include "../shipyard/ShipHardware.h"
#include "../shipyard/ValueParse.h"
#include "../world/ShipRenderer.h"
#include <filesystem>
#include <algorithm>
#include <iostream>

// ============================================================
// 常量
// ============================================================
namespace {
constexpr const char* kShipDir = "data/ships";
constexpr float kRowH = 30.f;          // 文件列表行高
constexpr float kPreviewLeft = 430.f;  // 预览区左边界（左侧留给文件列表）

// ════════════════════════════════════════════════════════════
// 护甲编辑器布局常量（左面板 50..430）
// ════════════════════════════════════════════════════════════
constexpr float kPanelX    = 50.f;
constexpr float kEditorTop = 118.f;    // 内容起始 y（标题下方 + 提示行）
constexpr float kBoxH      = 26.f;     // 输入框/按钮高度
constexpr float kRowGap    = 4.f;      // 行间距
constexpr float kWeightH   = 22.f;     // 重量标签行高

// 层行列位（相对 kPanelX）：[删层][材料][厚度][反射]
constexpr float kLDelW  = 50.f;
constexpr float kLMatX  = kPanelX + kLDelW + 6.f;  constexpr float kLMatW  = 60.f;
constexpr float kLThkX  = kLMatX + kLMatW + 6.f;   constexpr float kLThkW  = 60.f;
constexpr float kLRefX  = kLThkX + kLThkW + 6.f;   constexpr float kLRefW  = 64.f;

// 段行列位（缩进）：[删点][yStart][yEnd][wStart][wEnd][segments]
constexpr float kIndent = 16.f;
constexpr float kSDelX  = kPanelX + kIndent;   constexpr float kSDelW = 50.f;
constexpr float kS0X    = kSDelX + kSDelW + 6.f;  constexpr float kSW = 48.f;
constexpr float kS1X    = kS0X + kSW + 6.f;
constexpr float kS2X    = kS1X + kSW + 6.f;
constexpr float kS3X    = kS2X + kSW + 6.f;
constexpr float kS4X    = kS3X + kSW + 6.f;       constexpr float kS4W = 40.f;

// 层字段几何（k=0 材料 / 1 厚度）→ (左x, 宽)
sf::Vector2f layerFieldGeom(int k) {
    switch (k) {
    case 0:  return {kLMatX,  kLMatW};
    default: return {kLThkX,  kLThkW};
    }
}
// 段字段几何（k=0..4 yStart/yEnd/wStart/wEnd/segments）→ (左x, 宽)
sf::Vector2f sectionFieldGeom(int k) {
    switch (k) {
    case 0:  return {kS0X, kSW};
    case 1:  return {kS1X, kSW};
    case 2:  return {kS2X, kSW};
    case 3:  return {kS3X, kSW};
    default: return {kS4X, kS4W};
    }
}

// 材料指针 → 显示名：Material.h 共享 materialNameStr()
// 单层质量：ShipConfig.h 共享 ArmorLayerMassKg()

// 新建层/段的默认几何（AddLayer / AddSection 共用）
constexpr HullSection kDefaultSection{ -10.f, 10.f, 8.f, 8.f, 4 };

// 右上角导航按钮（Open/Save/Save As）：同尺寸同配色，仅文字/回调不同
Button makeNavButton(const char* text, std::function<void()> cb) {
    Button b;
    b.setText(text);
    b.setSize(sf::Vector2f(160.f, 50.f));
    b.setColors(sf::Color(40, 70, 110, 220), sf::Color(55, 95, 150, 240),
                sf::Color(28, 48, 80, 255));
    b.setCallback(std::move(cb));
    return b;
}
}

EditorState::EditorState()
    : m_titleText(getSharedFont(), "Ship Editor", 48)
    , m_hintText(getSharedFont(), "No ship files in data/ships/", 24)
    , m_armorHint(getSharedFont(), "", 16)
    , m_statusText(getSharedFont(), "", 16)
    , m_promptLabel(getSharedFont(), "Save As — file name:", 22)
{
    m_titleText.setFillColor(sf::Color::White);
    m_hintText.setFillColor(sf::Color(160, 170, 190, 255));
    m_promptLabel.setFillColor(sf::Color(200, 210, 230, 255));

    // 护甲编辑器提示（行格式说明）与状态（校验错误）
    m_armorHint.setFillColor(sf::Color(130, 145, 170, 255));
    m_armorHint.setString(
        "Layer: Del material | thickness | Ref\n"
        "Segment: Del yStart yEnd wStart wEnd segments");
    m_statusText.setFillColor(sf::Color(255, 120, 120, 255));

    m_backButton.setText("Back");
    m_backButton.setSize(sf::Vector2f(160.f, 50.f));
    m_backButton.setCallback([this]() { if (m_onBack) m_onBack(); });

    // 右上角三个按钮：Save As / Save / Open
    m_openButton = makeNavButton("Open", [this]() { openFileList(); });
    m_saveButton = makeNavButton("Save", [this]() {
        if (!m_shipLoaded) return;
        if (m_currentPath.empty()) { beginSaveAs(); return; }
        saveCurrent(m_currentPath);
    });
    m_saveAsButton = makeNavButton("Save As", [this]() {
        if (m_shipLoaded) beginSaveAs();
    });

    // Save As 弹窗：OK / Cancel
    m_okButton.setText("OK");
    m_okButton.setSize(sf::Vector2f(130.f, 44.f));
    m_okButton.setColors(
        sf::Color(40, 90, 60, 240),
        sf::Color(55, 120, 80, 255),
        sf::Color(24, 56, 38, 255));
    m_okButton.setCallback([this]() { confirmSaveAs(); });

    m_cancelButton.setText("Cancel");
    m_cancelButton.setSize(sf::Vector2f(130.f, 44.f));
    m_cancelButton.setColors(
        sf::Color(70, 70, 90, 240),
        sf::Color(95, 95, 120, 255),
        sf::Color(46, 46, 62, 255));
    m_cancelButton.setCallback([this]() { m_inputActive = false; });

    m_promptPanel.setFillColor(sf::Color(30, 36, 50, 245));

    // Save As 输入框：通用 TextInput 组件（样式与原手写框一致），Enter 提交
    m_inputBox.setSize(sf::Vector2f(420.f, 42.f));  // 实际尺寸在 layoutForWindow 覆盖
    m_inputBox.setBorderThickness(2.f);
    m_inputBox.setBorderColor(sf::Color(120, 140, 170, 220));
    m_inputBox.setFillColor(sf::Color(12, 16, 24, 255));
    m_inputBox.setTextColor(sf::Color(230, 235, 245, 255));
    m_inputBox.setOnConfirm([this]() { confirmSaveAs(); });

    m_background.setFillColor(sf::Color(16, 20, 28, 255));  // 深蓝灰，区分设置页
}

void EditorState::onEnter() {
}

void EditorState::onExit() {
}

// ============================================================
// 文件列表
// ============================================================

void EditorState::openFileList() {
    namespace fs = std::filesystem;

    // ★ 重新打开文件列表 → 清空当前工作区（预览内容、选中态、文档数据、保存目标）
    m_shipLoaded   = false;
    m_selectedFile = -1;
    m_armorPreview.ClearGeometry();        // 彻底清几何，不留上一艘船
    m_shipDoc = ShipConfigIO::ShipDocument{};  // 连字符串池一起归零，不留旧数据
    m_currentPath.clear();
    clearArmorEditor();                    // 清掉护甲编辑器的行控件

    m_shipFiles.clear();
    if (fs::exists(kShipDir) && fs::is_directory(kShipDir)) {
        for (const auto& entry : fs::directory_iterator(kShipDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".txt")
                m_shipFiles.push_back(entry.path().filename().string());
        }
    }
    std::sort(m_shipFiles.begin(), m_shipFiles.end());

    // 重建文本行
    m_fileRows.clear();
    for (const auto& f : m_shipFiles)
        m_fileRows.emplace_back(getSharedFont(), sf::String(f), 24);

    // 列表点击区域：左栏标题下方，高 = 行数 × 行高
    m_listArea = sf::FloatRect(sf::Vector2f(50.f, 100.f),
                               sf::Vector2f(340.f, kRowH * static_cast<float>(m_shipFiles.size())));
    m_listVisible = true;
}

void EditorState::loadShip(size_t idx) {
    if (idx >= m_shipFiles.size()) return;

    std::string path = std::string(kShipDir) + "/" + m_shipFiles[idx];
    std::string err;
    if (!ShipConfigIO::load(m_shipDoc, path, &err)) {
        std::cerr << "[Editor] ship load failed: " << path << " : " << err << "\n";
        return;
    }

    m_shipLoaded   = true;
    m_selectedFile = static_cast<int>(idx);
    m_currentPath  = path;     // 保存目标 = 加载来源
    m_listVisible  = false;
    m_zoom         = 1.f;  // 新舰船重置缩放（与游戏初始一致）

    rebuildArmorEditor();    // 左侧护甲编辑器：按 cfg 重建全部行控件 + 布局 + 预览
}

int EditorState::hitTestFileList(sf::Vector2i pixel) const {
    if (m_shipFiles.empty()) return -1;
    if (pixel.x < m_listArea.position.x ||
        pixel.x > m_listArea.position.x + m_listArea.size.x) return -1;
    float dy = static_cast<float>(pixel.y) - m_listArea.position.y;
    if (dy < 0.f || dy > m_listArea.size.y) return -1;
    int row = static_cast<int>(dy / kRowH);
    return (row >= 0 && row < static_cast<int>(m_shipFiles.size())) ? row : -1;
}

// ============================================================
// 事件 / 更新
// ============================================================

void EditorState::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    // Save As 弹窗是模态的：活动时吞掉其余所有事件
    if (m_inputActive) {
        m_okButton.handleEvent(event, window);
        m_cancelButton.handleEvent(event, window);
        m_inputBox.handleEvent(event, window);
        // Esc 关闭整个弹窗（输入框自身的 Esc 只负责失焦）
        if (const auto* kp = event.getIf<sf::Event::KeyPressed>())
            if (kp->code == sf::Keyboard::Key::Escape)
                m_inputActive = false;
        return;
    }

    // ── 护甲编辑器（加载舰船后，左侧面板）──
    // 顺序：先按钮后输入框 → 点击按钮时已聚焦输入框先失焦提交（onBlur）。
    // 结构变更（删层/删点/加层/加顶点）延迟到本事件处理尾部执行，防迭代器失效。
    if (m_shipLoaded && !m_listVisible) {
        for (auto& b : m_delLayerBtns)    b.handleEvent(event, window);
        for (auto& b : m_reflectBtns)     b.handleEvent(event, window);
        for (auto& b : m_addSectionBtns)  b.handleEvent(event, window);
        for (auto& b : m_delSectionBtns)  b.handleEvent(event, window);
        m_addLayerBtn.handleEvent(event, window);
        for (auto& r : m_armorRows)       r.box.handleEvent(event, window);
        applyPendingOp();
    }

    m_backButton.handleEvent(event, window);
    m_openButton.handleEvent(event, window);
    m_saveButton.handleEvent(event, window);
    m_saveAsButton.handleEvent(event, window);

    // 滚轮缩放（与游戏主循环 PlayingState 一致）
    if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mw->wheel == sf::Mouse::Wheel::Vertical) {
            m_zoom *= (mw->delta > 0) ? 0.9f : 1.1f;
            if (m_zoom < 0.2f) m_zoom = 0.2f;
            if (m_zoom > 20.0f) m_zoom = 20.0f;
        }
    }

    // 文件列表点击 → 选择加载舰船
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left && m_listVisible) {
            sf::Vector2i pixel(mb->position.x, mb->position.y);
            int idx = hitTestFileList(pixel);
            if (idx >= 0) loadShip(static_cast<size_t>(idx));
        }
    }

    // 窗口大小变化 → 重新布局（预览 viewport 依赖窗口尺寸）
    if (const auto* rs = event.getIf<sf::Event::Resized>()) {
        (void)rs;
        layoutForWindow(window);
    }
}

void EditorState::update(float deltaTime) {
    (void)deltaTime;
}

// ============================================================
// 保存
// ============================================================

void EditorState::saveCurrent(const std::string& path) {
    std::string err;
    if (!ShipConfigIO::save(m_shipDoc.cfg, path, &err)) {
        std::cerr << "[Editor] save failed: " << path << " : " << err << "\n";
        return;
    }
    m_currentPath = path;  // 保存目标与文件名同步
}

void EditorState::beginSaveAs() {
    if (!m_shipLoaded) return;

    // 预填当前文件名（去掉目录前缀），无则留空
    std::string base;
    if (!m_currentPath.empty()) {
        size_t slash = m_currentPath.find_last_of("/\\");
        base = m_currentPath.substr(slash == std::string::npos ? 0 : slash + 1);
    }
    m_inputBox.setText(base);
    m_inputBox.setFocused(true);  // 打开弹窗即聚焦，可直接输入
    m_inputActive = true;
}

void EditorState::confirmSaveAs() {
    std::string name = ValueParse::trim(m_inputBox.getText());

    // 去掉多余 ".txt" 后缀（"foo.txt" → "foo"；末尾无则保持）
    static const std::string kExt = ".txt";
    if (name.size() > kExt.size() &&
        name.compare(name.size() - kExt.size(), kExt.size(), kExt) == 0)
        name.erase(name.size() - kExt.size());

    // 拒绝空名 / 路径分隔符 / "." ".."（防止越出 data/ships 目录）
    if (name.empty() || name == "." ||
        name.find_first_of("/\\") != std::string::npos ||
        name.find("..") != std::string::npos) {
        std::cerr << "[Editor] invalid file name: '" << name << "'\n";
        return;  // 保持弹窗打开，让用户改正
    }

    saveCurrent(std::string(kShipDir) + "/" + name + ".txt");
    m_inputActive = false;  // 保存完成（含失败）都关弹窗
}

// ============================================================
// 护甲编辑器（逐层 / 逐段行编辑）
// ============================================================
// 数据流：cfg ←→ 行控件。结构变更（增删层/段）→ rebuildArmorEditor 整组重建；
// 字段提交（Enter / 失焦）→ commitField 只改 cfg + 重建预览，不重建控件（保住焦点）。
// ============================================================

void EditorState::rebuildArmorEditor() {
    clearArmorEditor();
    if (!m_shipLoaded) return;

    auto& layers = m_shipDoc.cfg.layers;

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

        // ── 反射切换按钮 ──
        Button ref;
        ref.setText(L.isReflective ? "Ref:Y" : "Ref:N");
        ref.setSize(sf::Vector2f(kLRefW, kBoxH));
        ref.setColors(sf::Color(60, 80, 60, 220), sf::Color(85, 115, 85, 240),
                      sf::Color(38, 52, 38, 255));
        ref.setCallback([this, li]() { toggleReflect(li); });
        m_reflectBtns.push_back(std::move(ref));

        // ── 层字段：材料 / 厚度（初始值统一走 fieldString，保证与提交后规范化一致）──
        addRow(FieldKey{li, -1, FieldKind::LayerMaterial},
               fieldString({li, -1, FieldKind::LayerMaterial}));
        addRow(FieldKey{li, -1, FieldKind::LayerThickness},
               fieldString({li, -1, FieldKind::LayerThickness}));

        // ── 重量标签（rebuildPreview 时刷新数值）──
        m_weightLabels.emplace_back(getSharedFont(), "", 18);
        m_weightLabels.back().setFillColor(sf::Color(190, 210, 235, 255));

        // ── 段行：删点按钮 + 5 字段 ──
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
            addRow(FieldKey{li, si, FieldKind::SecSegments}, fieldString({li, si, FieldKind::SecSegments}));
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
    rebuildPreview();
}

void EditorState::clearArmorEditor() {
    m_armorRows.clear();
    m_delLayerBtns.clear();
    m_reflectBtns.clear();
    m_delSectionBtns.clear();
    m_addSectionBtns.clear();
    m_weightLabels.clear();
}

void EditorState::addRow(const FieldKey& key, const std::string& text) {
    RowInput r;
    r.key = key;
    r.box.setBorderThickness(1.f);
    r.box.setBorderColor(sf::Color(100, 120, 150, 0));   // 透明：不画边框
    r.box.setFillColor(sf::Color(14, 18, 28, 0));        // 透明：不画填充
    r.box.setTextColor(sf::Color(225, 230, 240, 255));
    r.box.setText(text);
    r.box.setSize(sf::Vector2f(48.f, kBoxH));   // 实际尺寸/位置在 layoutArmorEditor 按 key 覆盖
    r.box.setOnConfirm([this, key]() { commitField(key); });
    r.box.setOnBlur([this, key]() { commitField(key); });
    m_armorRows.push_back(std::move(r));
}

// 按 (layer, section, kind) 把每个控件摆到面板上；尺寸也按字段类型定。
// 列序必须与 addRow 创建顺序一致：层 2 字段 → 每段 5 字段。
void EditorState::layoutArmorEditor() {
    if (!m_shipLoaded) return;
    const auto& layers = m_shipDoc.cfg.layers;

    m_armorHint.setPosition(sf::Vector2f(kPanelX, kEditorTop - 34.f));

    float y = kEditorTop;
    size_t rowIdx = 0, secBtn = 0, addSecBtn = 0, delBtn = 0, refBtn = 0, wgtIdx = 0;

    auto placeBox = [&](size_t ri, sf::Vector2f geom) {
        if (ri >= m_armorRows.size()) return;
        RowInput& r = m_armorRows[ri];
        r.box.setSize(sf::Vector2f(geom.y, kBoxH));
        r.box.setCenter(sf::Vector2f(geom.x + geom.y * 0.5f, y + kBoxH * 0.5f));
    };

    for (int li = 0; li < static_cast<int>(layers.size()); ++li) {
        const auto& L = layers[li];

        // ── 层行（y 固定本行）──
        if (delBtn  < m_delLayerBtns.size())  m_delLayerBtns[delBtn].setPosition({kPanelX, y});
        if (refBtn  < m_reflectBtns.size())   m_reflectBtns[refBtn].setPosition({kLRefX, y});
        ++delBtn; ++refBtn;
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
            for (int k = 0; k < 5; ++k) placeBox(rowIdx++, sectionFieldGeom(k));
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
    m_statusText.setPosition({kPanelX + 4.f, y});
}

void EditorState::rebuildPreview() {
    if (!m_shipLoaded) return;
    m_armorPreview.ClearGeometry();
    ShipHardware::BuildArmorGeometry(m_armorPreview, m_shipDoc.cfg);

    // 刷新每层重量标签
    const auto& layers = m_shipDoc.cfg.layers;
    for (size_t i = 0; i < layers.size() && i < m_weightLabels.size(); ++i)
        m_weightLabels[i].setString("Mass " + ValueParse::formatFloat(ArmorLayerMassKg(layers[i])) + " kg");
}

// cfg 当前值 → 规范字符串（提交成功后回写输入框 / 失败后还原用）
std::string EditorState::fieldString(const FieldKey& key) const {
    if (!m_shipLoaded) return "";
    const auto& layers = m_shipDoc.cfg.layers;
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
    case FieldKind::SecSegments: return std::to_string(s.segments);
    default: return "";
    }
}

// 校验输入 → 写回 cfg → 重建预览；失败则提示并把框还原为 cfg 当前值
void EditorState::commitField(const FieldKey& key) {
    if (!m_shipLoaded) return;
    const auto& layers = m_shipDoc.cfg.layers;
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
    HullLayerDef& L = m_shipDoc.cfg.layers[key.layer];

    if (key.section < 0) {
        switch (key.kind) {
        case FieldKind::LayerMaterial: {
            const std::string t = ValueParse::trim(text);
            const Material* m = ShipConfigIO::materialByName(t.c_str());
            if (!m) { ok = false; err = "unknown material: '" + t + "' (Steel/Tungsten/Aluminum/Titanium)"; }
            else L.material = m;
            break;
        }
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
        case FieldKind::SecSegments: {
            int v;
            if (!ValueParse::parseInt(text, v)) { ok = false; err = "invalid segments"; }
            else s.segments = std::max(1, v);
            break;
        }
        default: ok = false;
        }
    }

    if (!ok) {
        m_statusText.setString(err);
        row->box.setText(fieldString(key));      // 还原为 cfg 当前值
        return;
    }

    m_statusText.setString("");
    row->box.setText(fieldString(key));          // 规范化显示（%.9g 无损格式）
    rebuildPreview();
}

void EditorState::setPending(PendingOp op, int layer, int section) {
    m_pendingOp = op;
    m_pendingLayer = layer;
    m_pendingSection = section;
}

// 结构变更统一在此执行（handleEvent 尾部调用，防按钮回调里 erase 迭代器失效）
void EditorState::applyPendingOp() {
    if (m_pendingOp == PendingOp::None) return;
    const PendingOp op = m_pendingOp;
    const int li = m_pendingLayer, si = m_pendingSection;
    m_pendingOp = PendingOp::None;
    if (!m_shipLoaded) return;

    auto& layers = m_shipDoc.cfg.layers;
    switch (op) {
    case PendingOp::DeleteLayer:
        if (li >= 0 && li < static_cast<int>(layers.size())) {
            layers.erase(layers.begin() + li);
            rebuildArmorEditor();
        }
        break;
    case PendingOp::DeleteSection:
        if (li >= 0 && li < static_cast<int>(layers.size()) &&
            si >= 0 && si < static_cast<int>(layers[li].hullSections.size())) {
            layers[li].hullSections.erase(layers[li].hullSections.begin() + si);
            rebuildArmorEditor();
        }
        break;
    case PendingOp::AddLayer: {
        HullLayerDef d;
        d.material = &Materials::STEEL;
        d.thickness_m = 0.1f;
        d.isReflective = false;
        d.hullSections.push_back(kDefaultSection);
        layers.push_back(std::move(d));
        rebuildArmorEditor();
        break;
    }
    case PendingOp::AddSection:
        if (li >= 0 && li < static_cast<int>(layers.size())) {
            const auto& secs = layers[li].hullSections;
            // 有段则复制最后一段（便于连续建模），无段用默认
            HullSection s = secs.empty() ? kDefaultSection : secs.back();
            layers[li].hullSections.push_back(s);
            rebuildArmorEditor();
        }
        break;
    default:
        break;
    }
}

void EditorState::toggleReflect(int layerIdx) {
    if (!m_shipLoaded) return;
    const auto& layers = m_shipDoc.cfg.layers;
    if (layerIdx < 0 || layerIdx >= static_cast<int>(layers.size())) return;

    m_shipDoc.cfg.layers[layerIdx].isReflective =
        !m_shipDoc.cfg.layers[layerIdx].isReflective;
    if (layerIdx < static_cast<int>(m_reflectBtns.size()))
        m_reflectBtns[layerIdx].setText(m_shipDoc.cfg.layers[layerIdx].isReflective
                                            ? "Ref:Y" : "Ref:N");
    rebuildPreview();
}

// ============================================================
// 渲染
// ============================================================

void EditorState::render(sf::RenderWindow& window) {
    window.setView(window.getDefaultView());
    window.draw(m_background);
    window.draw(m_titleText);

    // ── 右侧舰船预览区 ──
    if (m_shipLoaded) {
        sf::Vector2u win = window.getSize();
        float w = static_cast<float>(win.x);
        float h = static_cast<float>(win.y);

        // 预览区背景（略亮于编辑器底色，让深色舰体填充可见）
        sf::RectangleShape pbg(m_previewArea.size);
        pbg.setPosition(m_previewArea.position);
        pbg.setFillColor(sf::Color(38, 42, 56, 255));
        window.draw(pbg);

        // 预览视图：中心 (0,0)=舰船本地原点，尺寸 = 区域 × 缩放（与游戏 view 语义一致）
        sf::View pv(sf::FloatRect(sf::Vector2f(-m_previewArea.size.x * 0.5f * m_zoom,
                                               -m_previewArea.size.y * 0.5f * m_zoom),
                                  sf::Vector2f(m_previewArea.size.x * m_zoom,
                                               m_previewArea.size.y * m_zoom)));
        pv.setViewport(sf::FloatRect(sf::Vector2f(m_previewArea.position.x / w,
                                                  m_previewArea.position.y / h),
                                     sf::Vector2f(m_previewArea.size.x / w,
                                                  m_previewArea.size.y / h)));
        window.setView(pv);
        ShipRenderer::draw(window, m_armorPreview);
        window.setView(window.getDefaultView());

        // 预览区边框
        sf::RectangleShape border(m_previewArea.size);
        border.setPosition(m_previewArea.position);
        border.setFillColor(sf::Color::Transparent);
        border.setOutlineColor(sf::Color(90, 110, 140, 200));
        border.setOutlineThickness(2.f);
        window.draw(border);
    }

    // ── 文件列表 ──
    if (m_listVisible) {
        sf::RectangleShape lbg(m_listArea.size);
        lbg.setPosition(m_listArea.position);
        lbg.setFillColor(sf::Color(30, 34, 46, 230));
        window.draw(lbg);

        if (m_shipFiles.empty()) {
            m_hintText.setPosition(sf::Vector2f(m_listArea.position.x + 12.f,
                                                m_listArea.position.y + 8.f));
            window.draw(m_hintText);
        } else {
            for (size_t i = 0; i < m_fileRows.size(); ++i) {
                auto& t = m_fileRows[i];
                t.setFillColor(static_cast<int>(i) == m_selectedFile
                                   ? sf::Color(255, 200, 80, 255)
                                   : sf::Color(200, 210, 230, 255));
                t.setPosition(sf::Vector2f(m_listArea.position.x + 12.f,
                                           m_listArea.position.y + 8.f
                                               + kRowH * static_cast<float>(i)));
                window.draw(t);
            }
        }
    }

    // ── 护甲编辑器（加载舰船后，左侧面板）──
    if (m_shipLoaded && !m_listVisible) {
        window.draw(m_armorHint);
        for (auto& t : m_weightLabels) window.draw(t);
        window.draw(m_statusText);
        for (auto& b : m_delLayerBtns)   b.render(window);
        for (auto& b : m_reflectBtns)    b.render(window);
        for (auto& b : m_addSectionBtns) b.render(window);
        for (auto& b : m_delSectionBtns) b.render(window);
        m_addLayerBtn.render(window);
        for (auto& r : m_armorRows)      r.box.render(window);
    }

    m_openButton.render(window);
    m_saveButton.render(window);
    m_saveAsButton.render(window);
    m_backButton.render(window);

    // ── Save As 弹窗 ──
    if (m_inputActive) {
        window.draw(m_promptPanel);
        window.draw(m_promptLabel);
        m_inputBox.render(window);
        m_okButton.render(window);
        m_cancelButton.render(window);
    }

    m_mouseCrosshair.drawAt(window, 1.f);  // 最后画，置顶
}

// ============================================================
// 布局
// ============================================================

void EditorState::layoutForWindow(const sf::RenderWindow& window) {
    sf::Vector2u sz = window.getSize();
    float w = static_cast<float>(sz.x);
    float h = static_cast<float>(sz.y);
    m_winSize = sf::Vector2f(w, h);
    m_background.setSize(sf::Vector2f(w, h));

    // 标题：左上
    m_titleText.setPosition(sf::Vector2f(50.f, 24.f));

    // 右上角三个按钮：Save As / Save / Open 自右向左排
    m_openButton.setPosition(sf::Vector2f(w - 210.f, 24.f));
    m_saveButton.setPosition(sf::Vector2f(w - 380.f, 24.f));
    m_saveAsButton.setPosition(sf::Vector2f(w - 550.f, 24.f));

    // 返回按钮：左下
    m_backButton.setPosition(sf::Vector2f(50.f, h - 80.f));

    // 右侧预览区：从 kPreviewLeft 到窗口右缘
    m_previewArea = sf::FloatRect(sf::Vector2f(kPreviewLeft, 0.f),
                                  sf::Vector2f(std::max(w - kPreviewLeft, 10.f), h));

    // ── Save As 弹窗：居中 ──
    const float pw = 460.f, ph = 210.f;
    const float px = (w - pw) * 0.5f, py = (h - ph) * 0.5f;
    m_promptPanel.setSize(sf::Vector2f(pw, ph));
    m_promptPanel.setPosition(sf::Vector2f(px, py));
    m_promptLabel.setPosition(sf::Vector2f(px + 20.f, py + 22.f));
    // 输入框：水平居中于弹窗，垂直在原框区中线（size/center 中心定位）
    const float boxW = pw - 40.f, boxH = 42.f;
    m_inputBox.setSize(sf::Vector2f(boxW, boxH));
    m_inputBox.setCenter(sf::Vector2f(px + pw * 0.5f, py + 68.f + boxH * 0.5f));
    m_okButton.setPosition(sf::Vector2f(px + 20.f, py + ph - 66.f));
    m_cancelButton.setPosition(sf::Vector2f(px + pw - 150.f, py + ph - 66.f));

    // ── 护甲编辑器重排（resize 后行控件跟随窗口，未加载时为空操作）──
    layoutArmorEditor();
}
