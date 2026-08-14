#include "EditorState.h"
#include "../core/Utility.h"
#include "../system/armor/ArmorSystem.h"
#include "../system/armor/Material.h"
#include "../world/ShipRenderer.h"
#include "../world/aimBox.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

// ============================================================
// EditorState — 舰船编辑器（实现）
// ============================================================

namespace {

// ── 字段控件（基类 FieldWidget 已在 EditorState.h 完整定义）──
struct TextField : FieldWidget {
    TextInput w;
    bool handleEvent(const sf::Event& e, const sf::RenderWindow& rw) override { return w.handleEvent(e, rw); }
    void render(sf::RenderWindow& rw) override { w.render(rw); }
    bool hasFocus() const override { return w.hasFocus(); }
};
struct DropField : FieldWidget {
    Dropdown w;
    bool handleEvent(const sf::Event& e, const sf::RenderWindow& rw) override { return w.handleEvent(e, rw); }
    void render(sf::RenderWindow& rw) override { w.render(rw); }
};
// 属性面板内的动作按钮（如 "Add Section" / "Delete Section"）。
// 回调必须只改数据+置脏标记（update() 里重建字段），否则回调里重建会析构自身。
struct ButtonField : FieldWidget {
    Button b;
    bool handleEvent(const sf::Event& e, const sf::RenderWindow& rw) override { return b.handleEvent(e, rw); }
    void render(sf::RenderWindow& rw) override { b.render(rw); }
};
// 只读信息行（如储罐容量：由几何×密度推导，装配时覆盖，不可手改）
struct LabelField : FieldWidget {
    explicit LabelField(const sf::Font& font) : label(font), value(font) {}
    sf::Text label;
    sf::Text value;
    bool handleEvent(const sf::Event&, const sf::RenderWindow&) override { return false; }
    void render(sf::RenderWindow& rw) override { rw.draw(label); rw.draw(value); }
};

// ── 布局常量 ──
const float TREE_LIST_TOP = 150.f;
const float TREE_ROW_H    = 26.f;
const float FIELD_X       = 1380.f;   // 属性面板值列起点（标签右对齐到其左侧）
const float FIELDS_TOP    = 100.f;

// ── 配色 ──
const sf::Color COL_BG(16, 20, 26);
const sf::Color COL_PANEL(22, 26, 32);
const sf::Color COL_PANEL_ODD(25, 30, 37);
const sf::Color COL_SEP(40, 46, 56);
const sf::Color COL_TEXT(210, 218, 228);
const sf::Color COL_TEXT_DIM(120, 130, 144);
const sf::Color COL_SEL(46, 74, 108);
const sf::Color COL_TITLE(222, 227, 233);
const sf::Color COL_STATUS(255, 180, 120);

// ── 选中高亮色 ──
const sf::Color ACCENT_STROKE(255, 200, 60, 235);
const sf::Color ACCENT_FILL(255, 200, 60, 55);

// ── 小工具 ──
int idxOfValue(const ShipConfigIO::OptionList& opts, int value) {
    for (size_t i = 0; i < opts.size(); ++i)
        if (opts[i].second == value) return static_cast<int>(i);
    return 0;
}
int idxOfName(const std::vector<std::string>& names, const std::string& v) {
    for (size_t i = 0; i < names.size(); ++i)
        if (names[i] == v) return static_cast<int>(i);
    return 0;
}
std::string strOr(const char* s, const char* fallback) {
    return (s && *s) ? std::string(s) : std::string(fallback);
}
std::string roleName(ModuleRole r) {
    const auto opts = ShipConfigIO::moduleRoleOptions();
    return opts[static_cast<size_t>(idxOfValue(opts, static_cast<int>(r)))].first;
}
std::string trimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t");
    return s.substr(a, b - a + 1);
}

}  // namespace

// ============================================================
// 构造 / 回调
// ============================================================

EditorState::EditorState()
    : m_titleText(getSharedFont()),
      m_fileText(getSharedFont())
{
    // 舰船目录按 findShipFile 同搜索序解析（main.exe 可能从 build/ 运行）
    m_shipsDir = ShipConfigIO::findShipDir();

    // ── 工具栏按钮 ──
    auto styleBar = [](Button& b, const char* label, const sf::Vector2f& pos) {
        b.setSize(sf::Vector2f(78.f, 36.f));
        b.setPosition(pos);
        b.setText(label);
        b.setColors(sf::Color(52, 60, 72), sf::Color(72, 84, 100), sf::Color(34, 40, 50));
    };
    styleBar(m_btnBack,   "Back",   {12.f, 12.f});
    styleBar(m_btnNew,    "New",    {96.f, 12.f});
    styleBar(m_btnOpen,   "Open",   {180.f, 12.f});
    styleBar(m_btnSave,   "Save",   {264.f, 12.f});
    styleBar(m_btnSaveAs, "SaveAs", {348.f, 12.f});
    styleBar(m_btnTest,   "Test",   {432.f, 12.f});

    m_btnBack.setCallback([this]() { releaseAllFieldFocus(); if (m_onBack) m_onBack(); });
    m_btnNew.setCallback([this]() { releaseAllFieldFocus(); newShip(); });
    m_btnOpen.setCallback([this]() { releaseAllFieldFocus(); m_modal = Modal::Open; scanShipFiles(); m_modalScroll = 0.f; });
    m_btnSave.setCallback([this]() { releaseAllFieldFocus(); doSave(); });
    m_btnSaveAs.setCallback([this]() { releaseAllFieldFocus(); requestSaveAs(); });
    m_btnTest.setCallback([this]() { requestTest(); });

    // ── 树面板操作按钮 ──
    auto styleTree = [](Button& b, const char* label, const sf::Vector2f& pos) {
        b.setSize(sf::Vector2f(184.f, 30.f));
        b.setPosition(pos);
        b.setText(label);
        b.setColors(sf::Color(44, 52, 64), sf::Color(62, 74, 90), sf::Color(30, 36, 46));
    };
    styleTree(m_btnAddLayer,   "Add Layer",   {12.f, 70.f});
    styleTree(m_btnAddModule,  "Add Module",  {204.f, 70.f});
    styleTree(m_btnAddSection, "Add Section", {12.f, 108.f});
    styleTree(m_btnRemove,     "Remove",      {204.f, 108.f});
    m_btnAddLayer.setCallback([this]() { addLayer(); });
    m_btnAddModule.setCallback([this]() { addModule(); });
    m_btnAddSection.setCallback([this]() { addSection(); });
    m_btnRemove.setCallback([this]() { removeSelected(); });

    // ── 标题 / 文件 ──
    m_titleText.setString("SHIP EDITOR");
    m_titleText.setCharacterSize(22);
    m_titleText.setFillColor(COL_TITLE);
    m_titleText.setPosition(sf::Vector2f(560.f, 18.f));
    m_fileText.setCharacterSize(17);
    m_fileText.setFillColor(COL_TEXT_DIM);
    m_fileText.setPosition(sf::Vector2f(760.f, 24.f));

    // ── 模态控件 ──
    m_saveNameInput.setLabel("File:");
    m_saveNameInput.setSize(sf::Vector2f(300.f, 30.f));
    m_saveNameInput.setPosition(sf::Vector2f(600.f, 340.f));
    m_saveNameInput.setOnCommit([this](const std::string&) { finishSaveAs(); });

    m_btnModalCancel.setSize(sf::Vector2f(100.f, 34.f));
    m_btnModalCancel.setPosition(sf::Vector2f(880.f, 430.f));
    m_btnModalCancel.setText("Cancel");
    m_btnModalCancel.setColors(sf::Color(80, 44, 44), sf::Color(120, 60, 60), sf::Color(50, 24, 24));
    m_btnModalCancel.setCallback([this]() { m_modal = Modal::None; m_pendingTest = false; });

    m_btnModalOk.setSize(sf::Vector2f(100.f, 34.f));
    m_btnModalOk.setPosition(sf::Vector2f(760.f, 430.f));
    m_btnModalOk.setText("Save");
    m_btnModalOk.setColors(sf::Color(44, 80, 44), sf::Color(60, 120, 60), sf::Color(24, 50, 24));
    m_btnModalOk.setCallback([this]() { finishSaveAs(); });

    // 初始：一个可编辑的空白舰 + 打开对话框
    newShip();
    m_modal = Modal::Open;
    scanShipFiles();
}

EditorState::~EditorState() = default;

// ============================================================
// 生命周期
// ============================================================

void EditorState::onEnter() {}
void EditorState::onExit() {}

void EditorState::update(float deltaTime) {
    if (m_treeDirty) { rebuildTree(); m_treeDirty = false; }
    if (m_fieldsDirty && !anyFieldFocused()) rebuildFields();
    if (m_statusTimer > 0.f) {
        m_statusTimer -= deltaTime;
        if (m_statusTimer <= 0.f) m_status.clear();
    }
}

// ============================================================
// 事件
// ============================================================

void EditorState::handleEvent(const sf::Event& e, sf::RenderWindow& w) {
    w.setView(w.getDefaultView());
    if (m_modal != Modal::None) { handleModalEvent(e, w); return; }

    // 非属性面板区域的左键：先提交任何聚焦字段（防丢失修改）
    if (e.is<sf::Event::MouseButtonPressed>()) {
        const auto* mb = e.getIf<sf::Event::MouseButtonPressed>();
        if (mb->button == sf::Mouse::Button::Left) {
            sf::Vector2f p = w.mapPixelToCoords(sf::Mouse::getPosition(w));
            if (p.x < PROPS_X) releaseAllFieldFocus();
        }
    }

    // 工具栏 + 树操作按钮
    for (Button* b : {&m_btnBack, &m_btnNew, &m_btnOpen, &m_btnSave, &m_btnSaveAs, &m_btnTest})
        if (b->handleEvent(e, w)) return;
    for (Button* b : {&m_btnAddLayer, &m_btnAddModule, &m_btnAddSection, &m_btnRemove})
        if (b->handleEvent(e, w)) return;

    if (e.is<sf::Event::MouseButtonPressed>()) {
        const auto* mb = e.getIf<sf::Event::MouseButtonPressed>();
        if (mb->button != sf::Mouse::Button::Left) return;
        sf::Vector2f p = w.mapPixelToCoords(sf::Mouse::getPosition(w));
        if (p.x < TREE_W) { handleTreeClick(p); return; }
        if (p.x >= PROPS_X) {
            for (auto& f : m_fields)
                if (f->handleEvent(e, w)) break;
            return;
        }
        return;   // 预览区等：消费
    }

    if (e.is<sf::Event::MouseWheelScrolled>()) {
        const auto* mw = e.getIf<sf::Event::MouseWheelScrolled>();
        sf::Vector2f p = w.mapPixelToCoords(sf::Mouse::getPosition(w));
        if (p.x < TREE_W) {
            float max = std::max(0.f, static_cast<float>(m_treeRows.size()) * TREE_ROW_H
                                         - (1200.f - TREE_LIST_TOP));
            m_treeScroll = std::clamp(m_treeScroll - mw->delta * 30.f, 0.f, max);
        } else if (p.x >= PROPS_X) {
            float max = std::max(0.f, static_cast<float>(m_fields.size()) * ROW_H
                                         - (1200.f - FIELDS_TOP));
            m_propScroll = std::clamp(m_propScroll - mw->delta * ROW_H, 0.f, max);
            layoutFields();
        }
        return;
    }

    // 键盘 → 字段
    if (e.is<sf::Event::KeyPressed>() || e.is<sf::Event::TextEntered>()) {
        for (auto& f : m_fields)
            if (f->handleEvent(e, w)) break;
    }
}

// ============================================================
// 渲染
// ============================================================

void EditorState::render(sf::RenderWindow& w) {
    w.setView(w.getDefaultView());
    rebuildPreviewIfDirty();

    // 背景
    sf::RectangleShape bg(sf::Vector2f(1600.f, 1200.f));
    bg.setFillColor(COL_BG);
    w.draw(bg);

    // ── 实时预览（世界视图）──
    if (hasGeometry() && m_armor) {
        sf::FloatRect aabb = m_previewAABB;
        if (aabb.size.x < 1.f) aabb.size.x = 1.f;
        if (aabb.size.y < 1.f) aabb.size.y = 1.f;
        const float pad = 70.f;
        sf::Vector2f c(aabb.position.x + aabb.size.x * 0.5f,
                       aabb.position.y + aabb.size.y * 0.5f);
        sf::Vector2f vs(std::max(aabb.size.x, 220.f) + pad * 2.f,
                        std::max(aabb.size.y, 220.f) + pad * 2.f);
        sf::View pv(sf::FloatRect(c - vs * 0.5f, vs));
        pv.setViewport(sf::FloatRect({TREE_W / 1600.f, TOOLBAR_H / 1200.f},
                                     {(PROPS_X - TREE_W) / 1600.f,
                                      (1200.f - TOOLBAR_H) / 1200.f}));
        w.setView(pv);
        drawGrid(w, pv);
        ShipRenderer::draw(w, *m_armor);
        drawSelectionHighlight(w);
        w.setView(w.getDefaultView());
    } else {
        sf::Text hint(getSharedFont(), "No ship geometry — add a Layer or Module in the tree.");
        hint.setCharacterSize(22);
        hint.setFillColor(COL_TEXT_DIM);
        sf::FloatRect hb = hint.getLocalBounds();
        hint.setPosition(sf::Vector2f(TREE_W + (PROPS_X - TREE_W) * 0.5f - hb.size.x * 0.5f,
                                      (1200.f + TOOLBAR_H) * 0.5f));
        w.draw(hint);
    }

    // ── 面板底 + 分隔线 ──
    sf::RectangleShape treeBg(sf::Vector2f(TREE_W, 1200.f - TOOLBAR_H));
    treeBg.setPosition(sf::Vector2f(0.f, TOOLBAR_H));
    treeBg.setFillColor(COL_PANEL);
    w.draw(treeBg);
    sf::RectangleShape propsBg(sf::Vector2f(1600.f - PROPS_X, 1200.f - TOOLBAR_H));
    propsBg.setPosition(sf::Vector2f(PROPS_X, TOOLBAR_H));
    propsBg.setFillColor(COL_PANEL);
    w.draw(propsBg);
    for (float x : {TREE_W - 1.f, PROPS_X - 1.f}) {
        sf::RectangleShape sep(sf::Vector2f(2.f, 1200.f - TOOLBAR_H));
        sep.setPosition(sf::Vector2f(x, TOOLBAR_H));
        sep.setFillColor(COL_SEP);
        w.draw(sep);
    }

    drawTree(w);
    drawProps(w);
    drawToolbar(w);

    if (!m_status.empty()) {
        sf::Text st(getSharedFont(), m_status);
        st.setCharacterSize(18);
        st.setFillColor(COL_STATUS);
        st.setPosition(sf::Vector2f(12.f, 1162.f));
        w.draw(st);
    }

    if (m_modal != Modal::None) renderModal(w);

    // OS 光标全局隐藏（main.cpp），编辑器自绘十字指针
    MouseCrosshair crosshair;
    crosshair.drawAt(w, 1.f);
}

// ============================================================
// 树面板
// ============================================================

void EditorState::rebuildTree() {
    m_treeRows.clear();
    const ShipConfig& c = m_doc.cfg;

    m_treeRows.push_back({ "Ship: " + strOr(c.name, "Unnamed"), 0, {Target::Ship, -1, -1, -1, -1} });
    m_treeRows.push_back({ "Combat", 1, {Target::Combat, -1, -1, -1, -1} });
    m_treeRows.push_back({ "   Nuke profile", 2, {Target::CombatNuke, -1, -1, -1, -1} });
    m_treeRows.push_back({ "Control", 1, {Target::Control, -1, -1, -1, -1} });

    for (int i = 0; i < static_cast<int>(c.layers.size()); ++i) {
        const HullLayerDef& L = c.layers[static_cast<size_t>(i)];
        m_treeRows.push_back({ "Layer " + std::to_string(i) + ": " + strOr(L.name, "?"),
                               1, {Target::Layer, i, -1, -1, -1} });
        for (int j = 0; j < static_cast<int>(L.hullSections.size()); ++j)
            m_treeRows.push_back({ "   Section " + std::to_string(j),
                                   2, {Target::Section, i, j, -1, -1} });
    }

    for (int i = 0; i < static_cast<int>(c.modules.size()); ++i) {
        const ShipModule& m = c.modules[static_cast<size_t>(i)];
        m_treeRows.push_back({ "Module " + std::to_string(i) + ": " + strOr(m.id, "?")
                               + " [" + roleName(m.role) + "]",
                               1, {Target::Module, -1, -1, i, -1} });
        switch (m.role) {
        case ModuleRole::Gun:
            m_treeRows.push_back({ "   Gun", 2, {Target::Gun, -1, -1, i, -1} });
            for (int j = 0; j < static_cast<int>(m.gun.slots.size()); ++j)
                m_treeRows.push_back({ "      Slot " + std::to_string(j) + ": "
                                       + strOr(m.gun.slots[static_cast<size_t>(j)].ammo.name, "?"),
                                       3, {Target::GunSlot, -1, -1, i, j} });
            break;
        case ModuleRole::Launcher:
            m_treeRows.push_back({ "   Launcher", 2, {Target::Launcher, -1, -1, i, -1} });
            m_treeRows.push_back({ "      Profile", 3, {Target::LauncherProfile, -1, -1, i, -1} });
            break;
        case ModuleRole::Magazine:
            m_treeRows.push_back({ "   Magazine", 2, {Target::Magazine, -1, -1, i, -1} });
            m_treeRows.push_back({ "      Ammo", 3, {Target::MagazineAmmo, -1, -1, i, -1} });
            m_treeRows.push_back({ "         Warhead", 4, {Target::MagazineWarhead, -1, -1, i, -1} });
            break;
        case ModuleRole::Ciws:
            m_treeRows.push_back({ "   CIWS", 2, {Target::Ciws, -1, -1, i, -1} });
            break;
        case ModuleRole::Tank:
            m_treeRows.push_back({ "   Tank", 2, {Target::Tank, -1, -1, i, -1} });
            break;
        case ModuleRole::Engine:
            m_treeRows.push_back({ "   Engine", 2, {Target::Engine, -1, -1, i, -1} });
            break;
        default:
            break;   // Hull / Nozzle 无负载
        }
    }
}

void EditorState::drawTree(sf::RenderWindow& w) {
    for (size_t i = 0; i < m_treeRows.size(); ++i) {
        float y = TREE_LIST_TOP + static_cast<float>(i) * TREE_ROW_H - m_treeScroll;
        if (y < TREE_LIST_TOP - TREE_ROW_H || y > 1200.f) continue;
        const TreeRow& r = m_treeRows[i];
        bool sel = selMatches(r.sel, m_sel);
        if (sel) {
            sf::RectangleShape rowBg(sf::Vector2f(TREE_W - 6.f, TREE_ROW_H - 2.f));
            rowBg.setPosition(sf::Vector2f(3.f, y + 1.f));
            rowBg.setFillColor(COL_SEL);
            w.draw(rowBg);
        }
        sf::Text t(getSharedFont(), r.label);
        t.setCharacterSize(17);
        t.setFillColor(sel ? COL_TITLE : COL_TEXT);
        t.setPosition(sf::Vector2f(14.f + static_cast<float>(r.depth) * 15.f, y + 3.f));
        w.draw(t);
    }

    // 树面板操作按钮（Add/Remove，位于列表上方）
    m_btnAddLayer.render(w);
    m_btnAddModule.render(w);
    m_btnAddSection.render(w);
    m_btnRemove.render(w);
}

void EditorState::handleTreeClick(const sf::Vector2f& p) {
    if (p.y < TREE_LIST_TOP) return;
    float y0 = TREE_LIST_TOP - m_treeScroll;
    int idx = static_cast<int>(std::floor((p.y - y0) / TREE_ROW_H));
    if (idx >= 0 && idx < static_cast<int>(m_treeRows.size())) {
        m_sel = m_treeRows[static_cast<size_t>(idx)].sel;
        rebuildFields();
    }
}

bool EditorState::selMatches(const Sel& a, const Sel& b) {
    return a.target == b.target && a.layer == b.layer && a.section == b.section
        && a.module == b.module && a.slot == b.slot;
}

// ============================================================
// 属性面板
// ============================================================

std::string EditorState::selTitle() {
    const ShipConfig& c = m_doc.cfg;
    switch (m_sel.target) {
    case Target::Ship:      return "Ship";
    case Target::Combat:    return "Combat";
    case Target::CombatNuke:return "Combat > Nuke profile";
    case Target::Control:   return "Control";
    case Target::Layer:
        if (m_sel.layer >= 0 && m_sel.layer < static_cast<int>(c.layers.size()))
            return "Layer " + std::to_string(m_sel.layer) + ": " + strOr(c.layers[static_cast<size_t>(m_sel.layer)].name, "?");
        return "Layer";
    case Target::Section:
        if (m_sel.layer >= 0 && m_sel.layer < static_cast<int>(c.layers.size()))
            return "Layer " + std::to_string(m_sel.layer) + " > Section " + std::to_string(m_sel.section);
        return "Section";
    case Target::Module:
        if (m_sel.module >= 0 && m_sel.module < static_cast<int>(c.modules.size()))
            return "Module " + std::to_string(m_sel.module) + ": " + strOr(c.modules[static_cast<size_t>(m_sel.module)].id, "?");
        return "Module";
    case Target::Gun:      return "Gun payload";
    case Target::GunSlot:  return "Gun > Slot " + std::to_string(m_sel.slot);
    case Target::Launcher: return "Launcher payload";
    case Target::LauncherProfile: return "Launcher > Profile";
    case Target::Magazine: return "Magazine payload";
    case Target::MagazineAmmo:    return "Magazine > Ammo";
    case Target::MagazineWarhead: return "Magazine > Ammo > Warhead";
    case Target::Ciws:     return "CIWS payload";
    case Target::Tank:     return "Tank payload";
    case Target::Engine:   return "Engine payload";
    default:               return "Select an object";
    }
}

void EditorState::rebuildFields() {
    m_fields.clear();
    const ShipConfig& c = m_doc.cfg;

    auto addText = [&](const char* label, const std::string& value,
                       std::function<void(const std::string&)> onCommit) {
        auto f = std::make_unique<TextField>();
        f->w.setLabel(label);
        f->w.setValue(value);
        f->w.setOnCommit(std::move(onCommit));
        m_fields.push_back(std::move(f));
    };
    auto addDrop = [&](const char* label, const std::vector<std::string>& options, int sel,
                       std::function<void(int)> onSel) {
        auto f = std::make_unique<DropField>();
        f->w.setLabel(label);
        f->w.setOptions(options);
        f->w.setSelected(sel);
        f->w.setOnChange(std::move(onSel));
        m_fields.push_back(std::move(f));
    };
    auto addButton = [&](const char* text, std::function<void()> onClick) {
        auto f = std::make_unique<ButtonField>();
        f->b.setSize(sf::Vector2f(210.f, ROW_H - 8.f));
        f->b.setText(text);
        f->b.setColors(sf::Color(52, 60, 72), sf::Color(72, 88, 108), sf::Color(34, 40, 50));
        f->b.setCallback(std::move(onClick));
        m_fields.push_back(std::move(f));
    };

    // ── 基础字段类型 ──
    auto strField = [&](const char* label, const char* cur,
                        std::function<void(const char*)> apply) {
        addText(label, strOr(cur, ""), [this, apply](const std::string& s) {
            apply(s.empty() ? nullptr : internStr(s));
            m_previewDirty = true;
            m_treeDirty = true;   // 名字可能出现在树/标题
        });
    };
    auto floatField = [&](const char* label, float* ref) {
        addText(label, fmtFloat(*ref), [this, ref](const std::string& s) {
            float v;
            if (!parseFloatStr(s, v)) { setStatus("bad number: " + s); return; }
            *ref = v;
            m_previewDirty = true;
        });
    };
    auto intField = [&](const char* label, int* ref) {
        addText(label, std::to_string(*ref), [this, ref](const std::string& s) {
            int v;
            if (!parseIntStr(s, v)) { setStatus("bad int: " + s); return; }
            *ref = v;
            m_previewDirty = true;
        });
    };
    auto boolField = [&](const char* label, bool* ref) {
        addDrop(label, {"false", "true"}, *ref ? 1 : 0, [this, ref](int i) {
            *ref = (i == 1);
            m_previewDirty = true;
        });
    };
    auto enumField = [&](const char* label, const ShipConfigIO::OptionList& opts,
                         int curVal, std::function<void(int)> apply) {
        std::vector<std::string> names;
        names.reserve(opts.size());
        for (const auto& p : opts) names.push_back(p.first);
        addDrop(label, names, idxOfValue(opts, curVal),
            [this, opts, apply](int i) {
                if (i < 0 || i >= static_cast<int>(opts.size())) return;
                apply(opts[static_cast<size_t>(i)].second);
                m_previewDirty = true;
                m_treeDirty = true;    // 角色/形状名在树里
                m_fieldsDirty = true;  // 角色/形状切换 → 字段集合变化
            });
    };
    auto matField = [&](const char* label, const Material* cur,
                        std::function<void(const Material*)> apply) {
        const std::vector<std::string> names = ShipConfigIO::materialOptions();
        int sel = cur ? idxOfName(names, cur->name ? cur->name : "") : 0;
        addDrop(label, names, sel, [this, apply](int i) {
            const std::vector<std::string> names2 = ShipConfigIO::materialOptions();
            if (i < 0 || i >= static_cast<int>(names2.size())) return;
            apply(ShipConfigIO::materialByName(names2[static_cast<size_t>(i)].c_str()));
            m_previewDirty = true;
        });
    };
    auto colorField = [&](const char* label, sf::Color* ref) {
        addText(label, colorToStr(*ref), [this, ref](const std::string& s) {
            sf::Color c;
            if (!parseColorStr(s, c)) { setStatus("bad color (r,g,b): " + s); return; }
            *ref = c;
            m_previewDirty = true;
        });
    };
    auto readOnlyField = [&](const char* label, const std::string& value) {
        auto f = std::make_unique<LabelField>(getSharedFont());
        f->label.setFont(getSharedFont());
        f->label.setString(label);
        f->label.setCharacterSize(14);
        f->label.setFillColor(COL_TEXT_DIM);
        f->value.setFont(getSharedFont());
        f->value.setString(value);
        f->value.setCharacterSize(14);
        f->value.setFillColor(COL_STATUS);
        m_fields.push_back(std::move(f));
    };

    // ── 按选中对象生成字段 ──
    switch (m_sel.target) {
    case Target::Ship: {
        strField("name", c.name, [this](const char* v) { m_doc.cfg.name = v; });
        strField("prefabId", c.prefabId, [this](const char* v) { m_doc.cfg.prefabId = v; });
        enumField("baseClass", ShipConfigIO::baseClassOptions(), static_cast<int>(c.baseClass),
                  [this](int v) { m_doc.cfg.baseClass = static_cast<ShipConfig::BaseClass>(v); });
        floatField("structureMass", &m_doc.cfg.structureMass_kg);
        readOnlyField("装甲质量 (推导)", fmtFloat(ArmorMassKg(m_doc.cfg)) + " kg");
        readOnlyField("干质量 (装甲+结构)", fmtFloat(ShipDryMassKg(m_doc.cfg)) + " kg");
        floatField("maxAngularVel", &m_doc.cfg.maxAngularVel_dps);
        floatField("angularAccel", &m_doc.cfg.angularAccel_dps2);
        floatField("colliderW", &m_doc.cfg.colliderW);
        floatField("colliderH", &m_doc.cfg.colliderH);
        floatField("blockWidth", &m_doc.cfg.blockWidth_m);
        boolField("hasCrew", &m_doc.cfg.hasCrew);
        floatField("crewHP", &m_doc.cfg.crewHP);
        boolField("canTrackTarget", &m_doc.cfg.canTrackTarget);
        floatField("radarRange", &m_doc.cfg.radarRange_m);
        boolField("hasECM", &m_doc.cfg.hasECM);
        boolField("hasDecoy", &m_doc.cfg.hasDecoy);
        boolField("canRepair", &m_doc.cfg.canRepair);
        break;
    }
    case Target::Combat: {
        floatField("phi", &m_doc.cfg.combat.phi);
        floatField("ciwsMaxTime", &m_doc.cfg.combat.ciwsMaxTime);
        intField("asmSalvoCount", &m_doc.cfg.combat.asmSalvoCount);
        intField("maxBatchesPerShip", &m_doc.cfg.combat.maxBatchesPerShip);
        intField("maxBatchesGlobal", &m_doc.cfg.combat.maxBatchesGlobal);
        intField("batchSize", &m_doc.cfg.combat.batchSize);
        break;
    }
    case Target::CombatNuke: {
        floatField("proxDist", &m_doc.cfg.combat.nuke.proxDist);
        floatField("contactStandoff", &m_doc.cfg.combat.nuke.contactStandoff);
        floatField("navGain", &m_doc.cfg.combat.nuke.navGain);
        break;
    }
    case Target::Control: {
        floatField("throttleMin", &m_doc.cfg.control.throttleMin);
        floatField("throttleMax", &m_doc.cfg.control.throttleMax);
        floatField("afterburnerMax", &m_doc.cfg.control.afterburnerMax);
        break;
    }
    case Target::Layer: {
        if (m_sel.layer < 0 || m_sel.layer >= static_cast<int>(c.layers.size())) break;
        HullLayerDef& L = m_doc.cfg.layers[static_cast<size_t>(m_sel.layer)];
        strField("name", L.name, [&L](const char* v) { L.name = v; });
        matField("material", L.material, [&L](const Material* m) { L.material = m; });
        floatField("thickness", &L.thickness_m);
        boolField("reflective", &L.isReflective);
        addButton("+ Add Section", [this] { addSection(); });
        break;
    }
    case Target::Section: {
        if (m_sel.layer < 0 || m_sel.layer >= static_cast<int>(c.layers.size())) break;
        HullLayerDef& L = m_doc.cfg.layers[static_cast<size_t>(m_sel.layer)];
        if (m_sel.section < 0 || m_sel.section >= static_cast<int>(L.hullSections.size())) break;
        HullSection& S = L.hullSections[static_cast<size_t>(m_sel.section)];
        floatField("yStart", &S.yStart);
        floatField("yEnd", &S.yEnd);
        floatField("wStart", &S.wStart);
        floatField("wEnd", &S.wEnd);
        intField("segments", &S.segments);
        addButton("- Delete Section", [this] { removeSelected(); });
        break;
    }
    case Target::Module:
    case Target::Gun:
    case Target::GunSlot:
    case Target::Launcher:
    case Target::LauncherProfile:
    case Target::Magazine:
    case Target::MagazineAmmo:
    case Target::MagazineWarhead:
    case Target::Ciws:
    case Target::Tank:
    case Target::Engine: {
        if (m_sel.module < 0 || m_sel.module >= static_cast<int>(c.modules.size())) break;
        ShipModule& M = m_doc.cfg.modules[static_cast<size_t>(m_sel.module)];
        ModuleSpec& g = M.geom;
        int mi = m_sel.module;

        if (m_sel.target == Target::Module) {
            strField("id", M.id, [this, mi](const char* v) { m_doc.cfg.modules[static_cast<size_t>(mi)].id = v; });
            strField("name", g.name, [this, mi](const char* v) { m_doc.cfg.modules[static_cast<size_t>(mi)].geom.name = v; });
            enumField("role", ShipConfigIO::moduleRoleOptions(), static_cast<int>(M.role),
                      [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].role = static_cast<ModuleRole>(v); });
            enumField("shape", ShipConfigIO::moduleShapeOptions(), static_cast<int>(g.shape),
                      [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].geom.shape = static_cast<ModuleShape>(v); });
            floatField("cx", &g.cx);
            floatField("cy", &g.cy);
            floatField("hw", &g.hw);
            floatField("hh", &g.hh);
            floatField("bottomHW", &g.bottomHW);
            matField("material", g.material, [this, mi](const Material* m) { m_doc.cfg.modules[static_cast<size_t>(mi)].geom.material = m; });
            floatField("thickness", &g.thickness);
            colorField("color", &g.color);
            enumField("type", ShipConfigIO::moduleTypeOptions(), static_cast<int>(g.type),
                      [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].geom.type = static_cast<ModuleType>(v); });
            boolField("canCookoff", &M.canCookoff);
        }

        // 角色负载
        switch (M.role) {
        case ModuleRole::Gun: {
            if (m_sel.target == Target::Gun) {
                floatField("cooldown", &M.gun.cooldown_s);
                floatField("muzzleDist", &M.gun.muzzleDist_m);
            } else if (m_sel.target == Target::GunSlot) {
                if (m_sel.slot >= 0 && m_sel.slot < static_cast<int>(M.gun.slots.size())) {
                    AmmoSlot& s = M.gun.slots[static_cast<size_t>(m_sel.slot)];
                    AmmoType& a = s.ammo;
                    int si = m_sel.slot;
                    strField("name", a.name, [&M, si](const char* v) { M.gun.slots[static_cast<size_t>(si)].ammo.name = v; });
                    matField("material", a.projMaterial, [&M, si](const Material* m) { M.gun.slots[static_cast<size_t>(si)].ammo.projMaterial = m; });
                    floatField("radius", &a.projRadius_m);
                    floatField("length", &a.projLength_m);
                    floatField("speed", &a.bulletSpeed);
                    floatField("tracerWidth", &a.tracerWidth);
                    colorField("color", &a.color);
                    intField("ammoPerShot", &a.ammoPerShot);
                    intField("capacity", &s.capacity);
                }
            }
            break;
        }
        case ModuleRole::Launcher: {
            if (m_sel.target == Target::Launcher) {
                enumField("mission", ShipConfigIO::missionOptions(), static_cast<int>(M.launcher.mission),
                          [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].launcher.mission = static_cast<LauncherDef::Mission>(v); });
                floatField("cooldown", &M.launcher.cooldown_s);
                boolField("canBeamRiding", &M.launcher.canBeamRiding);
                strField("magazineModuleId", M.launcher.magazineModuleId,
                         [this, mi](const char* v) { m_doc.cfg.modules[static_cast<size_t>(mi)].launcher.magazineModuleId = v; });
            } else if (m_sel.target == Target::LauncherProfile) {
                floatField("navGain", &M.launcher.profile.navGain);
                enumField("fuze", ShipConfigIO::fuzeOptions(), static_cast<int>(M.launcher.profile.fuze),
                          [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].launcher.profile.fuze = static_cast<FuzeMode>(v); });
                floatField("proxDist", &M.launcher.profile.proxDist);
                floatField("contactStandoff", &M.launcher.profile.contactStandoff);
                boolField("isInterceptor", &M.launcher.profile.isInterceptor);
            }
            break;
        }
        case ModuleRole::Magazine: {
            if (m_sel.target == Target::Magazine) {
                intField("capacity", &M.magazine.capacity);
            } else if (m_sel.target == Target::MagazineAmmo) {
                MissileAmmoType& a = M.magazine.ammo;
                strField("name", a.name, [this, mi](const char* v) { m_doc.cfg.modules[static_cast<size_t>(mi)].magazine.ammo.name = v; });
                floatField("dryMass", &a.dryMass_kg);
                floatField("propellantMass", &a.propellantMass_kg);
                floatField("thrust", &a.thrust_N);
                floatField("exhaustVelocity", &a.exhaustVelocity_mps);
                floatField("defaultNavGain", &a.defaultNavGain);
                enumField("defaultFuze", ShipConfigIO::fuzeOptions(), static_cast<int>(a.defaultFuze),
                          [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].magazine.ammo.defaultFuze = static_cast<FuzeMode>(v); });
                floatField("defaultProxDist", &a.defaultProxDist);
                floatField("defaultStandoff", &a.defaultStandoff);
                matField("bodyMaterial", a.bodyScheme, [this, mi](const Material* m) { m_doc.cfg.modules[static_cast<size_t>(mi)].magazine.ammo.bodyScheme = m; });
                floatField("bodyThickness", &a.bodyThickness);
                floatField("bodyLength", &a.bodyLength);
                floatField("bodyWidth", &a.bodyWidth);
                intField("ammoPerShot", &a.ammoPerShot);
                colorField("color", &a.color);
            } else if (m_sel.target == Target::MagazineWarhead) {
                WarheadDef& wd = M.magazine.ammo.warheadDef;
                enumField("kind", ShipConfigIO::warheadKindOptions(), static_cast<int>(wd.kind),
                          [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].magazine.ammo.warheadDef.kind = static_cast<WarheadDef::Kind>(v); });
                matField("material", wd.material, [this, mi](const Material* m) { m_doc.cfg.modules[static_cast<size_t>(mi)].magazine.ammo.warheadDef.material = m; });
                floatField("radius", &wd.radius_m);
                floatField("length", &wd.length_m);
                floatField("yield", &wd.yield_J);
                floatField("plasmaMass", &wd.plasmaMass_kg);
            }
            break;
        }
        case ModuleRole::Ciws: {
            if (m_sel.target == Target::Ciws) {
                CiwsDef& ci = M.ciws;
                floatField("cooldown", &ci.cooldown_s);
                floatField("closingTime", &ci.closingTime_s);
                floatField("muzzleDist", &ci.muzzleDist_m);
                intField("capacity", &ci.capacity);
                strField("name", ci.ammo.name, [this, mi](const char* v) { m_doc.cfg.modules[static_cast<size_t>(mi)].ciws.ammo.name = v; });
                matField("material", ci.ammo.projMaterial, [this, mi](const Material* m) { m_doc.cfg.modules[static_cast<size_t>(mi)].ciws.ammo.projMaterial = m; });
                floatField("radius", &ci.ammo.projRadius_m);
                floatField("length", &ci.ammo.projLength_m);
                floatField("speed", &ci.ammo.bulletSpeed);
                floatField("tracerWidth", &ci.ammo.tracerWidth);
                colorField("color", &ci.ammo.color);
                intField("ammoPerShot", &ci.ammo.ammoPerShot);
            }
            break;
        }
        case ModuleRole::Tank: {
            if (m_sel.target == Target::Tank) {
                TankDef& t = M.tank;
                enumField("fluid", ShipConfigIO::fluidOptions(), static_cast<int>(t.fluid),
                          [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].tank.fluid = static_cast<FluidType>(v); });
                readOnlyField("容量 (几何×密度)", std::to_string(static_cast<int>(
                    TankCapacityKg(g.hw, g.hh, t.fluid))) + " kg");
                intField("priority", &t.priority);
                floatField("reserveFraction", &t.reserveFraction);
            }
            break;
        }
        case ModuleRole::Engine: {
            if (m_sel.target == Target::Engine) {
                EngineDef& e = M.engine;
                enumField("type", ShipConfigIO::engineTypeOptions(), static_cast<int>(e.type),
                          [this, mi](int v) { m_doc.cfg.modules[static_cast<size_t>(mi)].engine.type = static_cast<EngineDef::Type>(v); });
                readOnlyField("反应堆容积 (推导)", std::to_string(static_cast<int>(
                    ReactorVolumeM3(g.hw))) + " m³");
                floatField("expansionRatio", &e.expansionRatio);
                floatField("maxThrust", &e.maxThrust_N);
                floatField("exhaustVelocity", &e.exhaustVelocity_mps);
                floatField("propellantMass", &e.propellantMass_kg);
            }
            break;
        }
        default:
            break;
        }
        break;
    }
    default:
        break;
    }

    m_fieldsDirty = false;
    layoutFields();
}

void EditorState::layoutFields() {
    for (size_t i = 0; i < m_fields.size(); ++i) {
        float y = FIELDS_TOP + static_cast<float>(i) * ROW_H - m_propScroll;
        if (auto* t = dynamic_cast<TextField*>(m_fields[i].get()))
            t->w.setPosition(sf::Vector2f(FIELD_X, y));
        else if (auto* d = dynamic_cast<DropField*>(m_fields[i].get()))
            d->w.setPosition(sf::Vector2f(FIELD_X, y));
        else if (auto* bf = dynamic_cast<ButtonField*>(m_fields[i].get()))
            bf->b.setPosition(sf::Vector2f(FIELD_X, y + 3.f));
        else if (auto* lf = dynamic_cast<LabelField*>(m_fields[i].get())) {
            sf::FloatRect lb = lf->label.getLocalBounds();
            lf->label.setOrigin(sf::Vector2f(0.f, 0.f));
            lf->label.setPosition(sf::Vector2f(FIELD_X - 10.f - lb.size.x, y + 6.f));
            lf->value.setOrigin(sf::Vector2f(0.f, 0.f));
            lf->value.setPosition(sf::Vector2f(FIELD_X + 4.f, y + 6.f));
        }
    }
}

void EditorState::drawProps(sf::RenderWindow& w) {
    // 标题
    sf::Text title(getSharedFont(), selTitle());
    title.setCharacterSize(18);
    title.setFillColor(COL_TITLE);
    title.setPosition(sf::Vector2f(PROPS_X + 12.f, 72.f));
    w.draw(title);
    sf::RectangleShape line(sf::Vector2f(1600.f - PROPS_X - 24.f, 2.f));
    line.setPosition(sf::Vector2f(PROPS_X + 12.f, 96.f));
    line.setFillColor(COL_SEP);
    w.draw(line);

    for (size_t i = 0; i < m_fields.size(); ++i) {
        float y = FIELDS_TOP + static_cast<float>(i) * ROW_H - m_propScroll;
        if (y < FIELDS_TOP - ROW_H || y > 1200.f) continue;
        sf::RectangleShape rb(sf::Vector2f(1600.f - PROPS_X - 2.f, ROW_H - 2.f));
        rb.setPosition(sf::Vector2f(PROPS_X + 1.f, y));
        rb.setFillColor((i % 2 == 0) ? COL_PANEL : COL_PANEL_ODD);
        w.draw(rb);
        m_fields[i]->render(w);
    }
}

// ============================================================
// 工具栏
// ============================================================

void EditorState::drawToolbar(sf::RenderWindow& w) {
    sf::RectangleShape bar(sf::Vector2f(1600.f, TOOLBAR_H));
    bar.setFillColor(sf::Color(30, 34, 42));
    w.draw(bar);

    m_btnBack.render(w);   m_btnNew.render(w);   m_btnOpen.render(w);
    m_btnSave.render(w);   m_btnSaveAs.render(w); m_btnTest.render(w);

    w.draw(m_titleText);
    m_fileText.setString(m_filePath.empty() ? "(untitled)"
                                            : "file: " + m_filePath);
    w.draw(m_fileText);
}

// ============================================================
// 预览
// ============================================================

void EditorState::rebuildPreviewIfDirty() {
    if (!m_previewDirty) return;
    m_previewDirty = false;

    m_armor = std::make_unique<ArmorSystem>();
    const ShipConfig& c = m_doc.cfg;
    ArmorSystem& a = *m_armor;
    a.SetBlockWidth(c.blockWidth_m);
    for (size_t li = 0; li < c.layers.size(); ++li) {
        const HullLayerDef& L = c.layers[li];
        a.AddLayer(L.name, L.material, L.thickness_m);
        if (L.isReflective) a.SetLayerReflective(static_cast<int>(li), true);
        if (!L.hullSections.empty()) a.BuildHull(static_cast<int>(li), L.hullSections);
    }
    std::vector<ModuleSpec> specs;
    specs.reserve(c.modules.size());
    for (const auto& m : c.modules) specs.push_back(m.geom);
    if (!specs.empty()) a.BuildModules(specs);
    a.SetPosition(sf::Vector2f(0.f, 0.f));
    a.SetRotation(0.f);
    m_previewAABB = a.GetAABB();
}

void EditorState::drawGrid(sf::RenderWindow& w, const sf::View& v) {
    const float step = 25.f;
    sf::Vector2f c = v.getCenter();
    sf::Vector2f hs = v.getSize() * 0.5f;
    if ((c.x + hs.x - c.x + hs.x) / step > 400.f) return;   // 病态尺寸保护

    sf::VertexArray lines(sf::PrimitiveType::Lines);
    sf::Color col(40, 46, 56);
    float x0 = std::floor((c.x - hs.x) / step) * step;
    for (float x = x0; x <= c.x + hs.x; x += step) {
        lines.append(sf::Vertex{{x, c.y - hs.y}, col});
        lines.append(sf::Vertex{{x, c.y + hs.y}, col});
    }
    float y0 = std::floor((c.y - hs.y) / step) * step;
    for (float y = y0; y <= c.y + hs.y; y += step) {
        lines.append(sf::Vertex{{c.x - hs.x, y}, col});
        lines.append(sf::Vertex{{c.x + hs.x, y}, col});
    }
    // 轴线
    sf::Color ax(72, 84, 98);
    lines.append(sf::Vertex{{c.x - hs.x, 0.f}, ax});
    lines.append(sf::Vertex{{c.x + hs.x, 0.f}, ax});
    lines.append(sf::Vertex{{0.f, c.y - hs.y}, ax});
    lines.append(sf::Vertex{{0.f, c.y + hs.y}, ax});
    // 原点十字
    sf::Color cen(96, 116, 148);
    lines.append(sf::Vertex{{-6.f, 0.f}, cen});
    lines.append(sf::Vertex{{6.f, 0.f}, cen});
    lines.append(sf::Vertex{{0.f, -6.f}, cen});
    lines.append(sf::Vertex{{0.f, 6.f}, cen});
    w.draw(lines);
}

// 预览中高亮选中部件：层→描外廓甲片；段→梯形带；模块/载荷→描该模块甲片
void EditorState::drawSelectionHighlight(sf::RenderWindow& w) {
    if (!m_armor) return;
    const Sel& s = m_sel;
    const auto& plates = m_armor->GetPlates();

    sf::RenderStates add;
    add.blendMode = sf::BlendAdd;

    switch (s.target) {
    case Target::Layer: {
        sf::VertexArray lines(sf::PrimitiveType::Lines);
        for (const auto& p : plates)
            if (p.layerId == s.layer && p.moduleId < 0) {
                lines.append(sf::Vertex{m_armor->LocalToWorld(p.localA), ACCENT_STROKE});
                lines.append(sf::Vertex{m_armor->LocalToWorld(p.localB), ACCENT_STROKE});
            }
        w.draw(lines, add);
        break;
    }
    case Target::Section: {
        if (s.layer < 0 || s.layer >= static_cast<int>(m_doc.cfg.layers.size())) break;
        const auto& secs = m_doc.cfg.layers[static_cast<size_t>(s.layer)].hullSections;
        if (s.section < 0 || s.section >= static_cast<int>(secs.size())) break;
        const HullSection& hs = secs[static_cast<size_t>(s.section)];
        // 船体局部坐标：X=半宽方向(±w)，Y=船长方向(yStart..yEnd) —— 与 BuildHull 一致
        sf::ConvexShape poly(4);
        poly.setPoint(0, m_armor->LocalToWorld(sf::Vector2f(-hs.wStart, hs.yStart)));
        poly.setPoint(1, m_armor->LocalToWorld(sf::Vector2f( hs.wStart, hs.yStart)));
        poly.setPoint(2, m_armor->LocalToWorld(sf::Vector2f( hs.wEnd,   hs.yEnd)));
        poly.setPoint(3, m_armor->LocalToWorld(sf::Vector2f(-hs.wEnd,   hs.yEnd)));
        poly.setFillColor(ACCENT_FILL);
        poly.setOutlineColor(ACCENT_STROKE);
        poly.setOutlineThickness(3.f);
        w.draw(poly);
        break;
    }
    case Target::Module:
    case Target::Gun: case Target::GunSlot:
    case Target::Launcher: case Target::LauncherProfile:
    case Target::Magazine: case Target::MagazineAmmo: case Target::MagazineWarhead:
    case Target::Ciws: case Target::Tank: case Target::Engine: {
        sf::VertexArray lines(sf::PrimitiveType::Lines);
        for (const auto& p : plates)
            if (p.moduleId == s.module) {
                lines.append(sf::Vertex{m_armor->LocalToWorld(p.localA), ACCENT_STROKE});
                lines.append(sf::Vertex{m_armor->LocalToWorld(p.localB), ACCENT_STROKE});
            }
        w.draw(lines, add);
        break;
    }
    default:
        break;
    }
}

// ============================================================
// 文件操作
// ============================================================

void EditorState::newShip() {
    ShipConfigIO::ShipDocument doc;
    // 池与 cfg 指针必须同属一个 doc（m_doc 之后整体 move，地址才稳定）
    auto intern = [&doc](const std::string& s) -> const char* {
        return doc.strings.emplace_back(s).c_str();
    };
    ShipConfig& c = doc.cfg;
    c.prefabId = intern("new_ship");
    c.name     = intern("New Ship");
    c.baseClass = ShipConfig::BaseClass::Rocket;

    HullLayerDef L;
    L.name = intern("Hull");
    L.material = &Materials::STEEL;
    L.thickness_m = 0.1f;
    L.isReflective = false;
    HullSection sec;
    sec.yStart = -60.f; sec.yEnd = 60.f;
    sec.wStart = 25.f; sec.wEnd = 25.f;
    sec.segments = 5;
    L.hullSections.push_back(sec);
    c.layers.push_back(L);

    ShipModule M;
    M.id = intern("module_0");
    M.geom.name = intern("HullBlock");
    M.geom.shape = ModuleShape::Rect;
    M.geom.cx = 0.f; M.geom.cy = 0.f;
    M.geom.hw = 15.f; M.geom.hh = 25.f;
    M.geom.bottomHW = 0.f;
    M.geom.material = &Materials::STEEL;
    M.geom.thickness = 0.05f;
    M.geom.color = sf::Color(150, 150, 160);
    M.geom.type = ModuleType::Structure;
    M.role = ModuleRole::Hull;
    c.modules.push_back(M);

    m_doc = std::move(doc);
    m_filePath.clear();
    m_sel = Sel{};
    m_previewDirty = true;
    m_treeDirty = true;
    m_fieldsDirty = true;
    setStatus("new ship");
}

void EditorState::openShip(const std::string& path) {
    std::string err;
    if (!ShipConfigIO::load(m_doc, path, &err)) {
        setStatus("open failed: " + err);
        return;
    }
    m_filePath = path;
    m_sel = Sel{};
    m_previewDirty = true;
    m_treeDirty = true;
    m_fieldsDirty = true;
    m_modal = Modal::None;
    m_pendingTest = false;
    setStatus("opened " + path);
}

bool EditorState::saveToPath(const std::string& path) {
    std::string err;
    if (!ShipConfigIO::save(m_doc.cfg, path, &err)) {
        setStatus("save failed: " + err);
        return false;
    }
    m_filePath = path;
    setStatus("saved " + path);
    return true;
}

void EditorState::doSave() {
    if (m_filePath.empty()) { requestSaveAs(); return; }
    saveToPath(m_filePath);
}

void EditorState::requestSaveAs() {
    m_modal = Modal::SaveAs;
    std::string cur;
    if (!m_filePath.empty()) {
        cur = std::filesystem::path(m_filePath).filename().string();
    } else if (m_doc.cfg.prefabId && *m_doc.cfg.prefabId) {
        cur = std::string(m_doc.cfg.prefabId) + ".txt";
    } else {
        cur = "new_ship.txt";
    }
    m_saveNameInput.setValue(cur);
    m_modalScroll = 0.f;
}

void EditorState::finishSaveAs() {
    std::string name = trimStr(m_saveNameInput.getValue());
    if (name.empty()) { setStatus("empty filename"); return; }
    std::filesystem::path p(name);
    if (p.extension() != ".txt") name += ".txt";
    // 去掉非法文件名字符
    for (char& ch : name) {
        if (ch == '\\' || ch == '/' || ch == ':' || ch == '*' || ch == '?'
            || ch == '"' || ch == '<' || ch == '>' || ch == '|')
            ch = '_';
    }
    std::string path = m_shipsDir + name;
    // prefabId 用文件名主干（findShipFile 按 id 查找测试用）——先写配置再落盘
    std::string stem = name.substr(0, name.size() - 4);
    m_doc.cfg.prefabId = internStr(stem);
    m_treeDirty = true;
    if (!saveToPath(path)) return;

    m_modal = Modal::None;
    if (m_pendingTest) { m_pendingTest = false; launchTest(); }
}

void EditorState::scanShipFiles() {
    m_openFiles.clear();
    std::error_code ec;
    std::filesystem::directory_iterator it(m_shipsDir, ec);
    for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        if (it->is_regular_file(ec) && it->path().extension() == ".txt")
            m_openFiles.push_back(it->path().filename().string());
    }
    std::sort(m_openFiles.begin(), m_openFiles.end());
}

// ============================================================
// 测试
// ============================================================

std::string EditorState::validateShip() const {
    const ShipConfig& c = m_doc.cfg;
    for (const auto& m : c.modules) {
        if (m.role != ModuleRole::Launcher) continue;
        const char* mid = m.launcher.magazineModuleId;
        if (!mid || !*mid)
            return "Launcher '" + strOr(m.id, "?") + "': no magazineModuleId set";
        bool found = false;
        for (const auto& o : c.modules)
            if (o.role == ModuleRole::Magazine && o.id && std::strcmp(o.id, mid) == 0) { found = true; break; }
        if (!found)
            return "Launcher '" + strOr(m.id, "?") + "': magazine '" + std::string(mid) + "' not found";
    }
    return "";
}

void EditorState::requestTest() {
    releaseAllFieldFocus();
    std::string v = validateShip();
    if (!v.empty()) { setStatus(v); return; }
    if (m_filePath.empty()) { m_pendingTest = true; requestSaveAs(); return; }
    if (!saveToPath(m_filePath)) return;
    launchTest();
}

void EditorState::launchTest() {
    if (!m_onTest) { setStatus("no test callback"); return; }

    bool asPlayer = (m_doc.cfg.baseClass == ShipConfig::BaseClass::Body);
    const char* otherId = asPlayer ? "enemy_standard" : "player_standard";

    ShipConfigIO::ShipDocument playerDoc, enemyDoc;
    std::string err;
    std::string p = ShipConfigIO::findShipFile(otherId);
    if (p.empty()) { setStatus(std::string(otherId) + ": not found in data/ships"); return; }
    if (!ShipConfigIO::load(asPlayer ? enemyDoc : playerDoc, p, &err)) {
        setStatus(std::string(otherId) + " load failed: " + err);
        return;
    }
    if (asPlayer) playerDoc = std::move(m_doc);
    else          enemyDoc  = std::move(m_doc);

    m_onTest(std::move(playerDoc), std::move(enemyDoc));
}

// ============================================================
// 结构操作
// ============================================================

void EditorState::addLayer() {
    HullLayerDef L;
    L.name = internStr("Layer" + std::to_string(m_doc.cfg.layers.size()));
    L.material = &Materials::STEEL;
    L.thickness_m = 0.1f;
    m_doc.cfg.layers.push_back(L);
    m_sel = Sel{ Target::Layer, static_cast<int>(m_doc.cfg.layers.size()) - 1, -1, -1, -1 };
    m_previewDirty = m_treeDirty = m_fieldsDirty = true;
}

void EditorState::addSection() {
    if (m_sel.layer < 0 || m_sel.layer >= static_cast<int>(m_doc.cfg.layers.size())) {
        setStatus("select a layer first");
        return;
    }
    HullSection s;
    s.yStart = 0.f; s.yEnd = 50.f;
    s.wStart = 20.f; s.wEnd = 20.f;
    s.segments = 5;
    HullLayerDef& L = m_doc.cfg.layers[static_cast<size_t>(m_sel.layer)];
    L.hullSections.push_back(s);
    m_sel = Sel{ Target::Section, m_sel.layer, static_cast<int>(L.hullSections.size()) - 1, -1, -1 };
    m_previewDirty = m_treeDirty = m_fieldsDirty = true;
}

void EditorState::addModule() {
    int idx = static_cast<int>(m_doc.cfg.modules.size());
    ShipModule M;
    M.id = internStr("module_" + std::to_string(idx));
    M.geom.name = internStr("Module" + std::to_string(idx));
    M.geom.shape = ModuleShape::Rect;
    M.geom.cx = 0.f; M.geom.cy = 0.f;
    M.geom.hw = 12.f; M.geom.hh = 18.f;
    M.geom.material = &Materials::STEEL;
    M.geom.thickness = 0.05f;
    M.geom.color = sf::Color(150, 150, 160);
    M.geom.type = ModuleType::Structure;
    M.role = ModuleRole::Hull;
    m_doc.cfg.modules.push_back(M);
    m_sel = Sel{ Target::Module, -1, -1, idx, -1 };
    m_previewDirty = m_treeDirty = m_fieldsDirty = true;
}

void EditorState::addSlot() {
    int mi = m_sel.module;
    if (mi < 0 || mi >= static_cast<int>(m_doc.cfg.modules.size())
        || m_doc.cfg.modules[static_cast<size_t>(mi)].role != ModuleRole::Gun) {
        setStatus("select a Gun module first");
        return;
    }
    ShipModule& M = m_doc.cfg.modules[static_cast<size_t>(mi)];
    AmmoSlot s;
    s.ammo.name = "AP";
    s.ammo.projMaterial = &Materials::STEEL;
    s.ammo.projRadius_m = 0.04f;
    s.ammo.projLength_m = 0.0255f;
    s.ammo.bulletSpeed = 20000.f;
    s.ammo.color = sf::Color(255, 240, 100);
    s.ammo.ammoPerShot = 1;
    s.ammo.tracerWidth = 8.f;
    s.capacity = 1000;
    M.gun.slots.push_back(s);
    m_sel = Sel{ Target::GunSlot, -1, -1, mi, static_cast<int>(M.gun.slots.size()) - 1 };
    m_previewDirty = m_treeDirty = m_fieldsDirty = true;
}

void EditorState::removeSelected() {
    const Sel& s = m_sel;
    switch (s.target) {
    case Target::Layer: {
        if (s.layer < 0 || s.layer >= static_cast<int>(m_doc.cfg.layers.size())) return;
        m_doc.cfg.layers.erase(m_doc.cfg.layers.begin() + s.layer);
        break;
    }
    case Target::Section: {
        if (s.layer < 0 || s.layer >= static_cast<int>(m_doc.cfg.layers.size())) return;
        auto& secs = m_doc.cfg.layers[static_cast<size_t>(s.layer)].hullSections;
        if (s.section < 0 || s.section >= static_cast<int>(secs.size())) return;
        secs.erase(secs.begin() + s.section);
        break;
    }
    case Target::Module: {
        if (s.module < 0 || s.module >= static_cast<int>(m_doc.cfg.modules.size())) return;
        const char* removedId = m_doc.cfg.modules[static_cast<size_t>(s.module)].id;
        m_doc.cfg.modules.erase(m_doc.cfg.modules.begin() + s.module);
        // 清掉指向被删模块的发射器引用（防测试时 Build assert）
        for (auto& m : m_doc.cfg.modules)
            if (m.role == ModuleRole::Launcher && m.launcher.magazineModuleId
                && removedId && std::strcmp(m.launcher.magazineModuleId, removedId) == 0)
                m.launcher.magazineModuleId = nullptr;
        break;
    }
    case Target::GunSlot: {
        if (s.module < 0 || s.module >= static_cast<int>(m_doc.cfg.modules.size())) return;
        auto& slots = m_doc.cfg.modules[static_cast<size_t>(s.module)].gun.slots;
        if (s.slot < 0 || s.slot >= static_cast<int>(slots.size())) return;
        slots.erase(slots.begin() + s.slot);
        break;
    }
    default:
        setStatus("nothing removable selected");
        return;
    }
    m_sel = Sel{};
    m_previewDirty = m_treeDirty = m_fieldsDirty = true;
}

// ============================================================
// 模态对话框
// ============================================================

void EditorState::handleModalEvent(const sf::Event& e, sf::RenderWindow& w) {
    // 按钮位置按模态类型固定（与 renderModal 一致）
    if (m_modal == Modal::Open) {
        m_btnModalCancel.setPosition(sf::Vector2f(880.f, 800.f));
    } else {
        m_btnModalOk.setPosition(sf::Vector2f(760.f, 430.f));
        m_btnModalCancel.setPosition(sf::Vector2f(880.f, 430.f));
    }

    if (e.is<sf::Event::KeyPressed>()) {
        const auto* k = e.getIf<sf::Event::KeyPressed>();
        if (k->code == sf::Keyboard::Key::Escape) { m_modal = Modal::None; m_pendingTest = false; return; }
        if (m_modal == Modal::SaveAs) { m_saveNameInput.handleEvent(e, w); return; }
        return;
    }
    if (e.is<sf::Event::TextEntered>()) {
        if (m_modal == Modal::SaveAs) m_saveNameInput.handleEvent(e, w);
        return;
    }
    if (e.is<sf::Event::MouseWheelScrolled>()) {
        if (m_modal == Modal::Open) {
            const auto* mw = e.getIf<sf::Event::MouseWheelScrolled>();
            float max = std::max(0.f, static_cast<float>(m_openFiles.size()) * 28.f - 440.f);
            m_modalScroll = std::clamp(m_modalScroll - mw->delta * 28.f, 0.f, max);
        }
        return;
    }
    if (!e.is<sf::Event::MouseButtonPressed>()) return;
    const auto* mb = e.getIf<sf::Event::MouseButtonPressed>();
    if (mb->button != sf::Mouse::Button::Left) return;

    if (m_btnModalCancel.handleEvent(e, w)) return;

    if (m_modal == Modal::SaveAs) {
        m_btnModalOk.handleEvent(e, w);
        m_saveNameInput.handleEvent(e, w);
        return;
    }

    // Open：文件行点击
    sf::Vector2f p = w.mapPixelToCoords(sf::Mouse::getPosition(w));
    for (size_t i = 0; i < m_openFiles.size(); ++i) {
        sf::FloatRect r({560.f, 340.f + static_cast<float>(i) * 28.f - m_modalScroll},
                        {500.f, 26.f});
        if (r.contains(p)) {
            openShip(m_shipsDir + m_openFiles[i]);
            return;
        }
    }
    // 面板外 → 取消
    sf::FloatRect panel({540.f, 260.f}, {520.f, 560.f});
    if (!panel.contains(p)) { m_modal = Modal::None; m_pendingTest = false; }
}

void EditorState::renderModal(sf::RenderWindow& w) {
    sf::RectangleShape dim(sf::Vector2f(1600.f, 1200.f));
    dim.setFillColor(sf::Color(0, 0, 0, 150));
    w.draw(dim);

    if (m_modal == Modal::Open) {
        m_btnModalCancel.setPosition(sf::Vector2f(880.f, 800.f));
        sf::RectangleShape panel(sf::Vector2f(520.f, 560.f));
        panel.setPosition(sf::Vector2f(540.f, 260.f));
        panel.setFillColor(sf::Color(28, 34, 42));
        panel.setOutlineThickness(2.f);
        panel.setOutlineColor(COL_SEP);
        w.draw(panel);

        sf::Text title(getSharedFont(), "Open Ship File");
        title.setCharacterSize(24);
        title.setFillColor(COL_TITLE);
        title.setPosition(sf::Vector2f(560.f, 280.f));
        w.draw(title);
        sf::Text dir(getSharedFont(), "files in " + m_shipsDir);
        dir.setCharacterSize(15);
        dir.setFillColor(COL_TEXT_DIM);
        dir.setPosition(sf::Vector2f(560.f, 314.f));
        w.draw(dir);

        for (size_t i = 0; i < m_openFiles.size(); ++i) {
            float y = 340.f + static_cast<float>(i) * 28.f - m_modalScroll;
            if (y < 340.f || y > 780.f) continue;
            sf::Text t(getSharedFont(), m_openFiles[i]);
            t.setCharacterSize(18);
            t.setFillColor(COL_TEXT);
            t.setPosition(sf::Vector2f(572.f, y + 2.f));
            w.draw(t);
        }
        if (m_openFiles.empty()) {
            sf::Text none(getSharedFont(), "(no .txt files found)");
            none.setCharacterSize(18);
            none.setFillColor(COL_TEXT_DIM);
            none.setPosition(sf::Vector2f(572.f, 352.f));
            w.draw(none);
        }
        m_btnModalCancel.render(w);
    } else {   // SaveAs
        m_btnModalOk.setPosition(sf::Vector2f(760.f, 430.f));
        m_btnModalCancel.setPosition(sf::Vector2f(880.f, 430.f));
        sf::RectangleShape panel(sf::Vector2f(520.f, 240.f));
        panel.setPosition(sf::Vector2f(540.f, 260.f));
        panel.setFillColor(sf::Color(28, 34, 42));
        panel.setOutlineThickness(2.f);
        panel.setOutlineColor(COL_SEP);
        w.draw(panel);

        sf::Text title(getSharedFont(), "Save Ship As");
        title.setCharacterSize(24);
        title.setFillColor(COL_TITLE);
        title.setPosition(sf::Vector2f(560.f, 284.f));
        w.draw(title);

        sf::Text hint(getSharedFont(), "Enter filename (.txt added automatically)");
        hint.setCharacterSize(15);
        hint.setFillColor(COL_TEXT_DIM);
        hint.setPosition(sf::Vector2f(560.f, 316.f));
        w.draw(hint);

        m_saveNameInput.render(w);
        m_btnModalOk.render(w);
        m_btnModalCancel.render(w);
    }
}

// ============================================================
// 工具
// ============================================================

void EditorState::setStatus(const std::string& s) {
    m_status = s;
    m_statusTimer = 5.f;
}

bool EditorState::anyFieldFocused() const {
    for (const auto& f : m_fields)
        if (const TextField* t = dynamic_cast<const TextField*>(f.get()))
            if (t->w.hasFocus()) return true;
    return false;
}

void EditorState::releaseAllFieldFocus() {
    for (auto& f : m_fields)
        if (TextField* t = dynamic_cast<TextField*>(f.get()))
            t->w.releaseFocus();
}

std::string EditorState::fmtFloat(float v) {
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.6g", static_cast<double>(v));
    return std::string(buf);
}

bool EditorState::parseFloatStr(const std::string& s, float& out) {
    std::string t = trimStr(s);
    if (t.empty()) return false;
    float f = 0.f;
    auto res = std::from_chars(t.data(), t.data() + t.size(), f);
    if (res.ec != std::errc() || res.ptr != t.data() + t.size()) return false;
    out = f;
    return true;
}

bool EditorState::parseIntStr(const std::string& s, int& out) {
    std::string t = trimStr(s);
    if (t.empty()) return false;
    int i = 0;
    auto res = std::from_chars(t.data(), t.data() + t.size(), i);
    if (res.ec != std::errc() || res.ptr != t.data() + t.size()) return false;
    out = i;
    return true;
}

bool EditorState::parseColorStr(const std::string& s, sf::Color& out) {
    int r = 0, g = 0, b = 0;
    if (std::sscanf(s.c_str(), "%d,%d,%d", &r, &g, &b) != 3) return false;
    out = sf::Color(static_cast<uint8_t>(r), static_cast<uint8_t>(g),
                    static_cast<uint8_t>(b));
    return true;
}

std::string EditorState::colorToStr(const sf::Color& c) {
    return std::to_string(static_cast<int>(c.r)) + ","
         + std::to_string(static_cast<int>(c.g)) + ","
         + std::to_string(static_cast<int>(c.b));
}
