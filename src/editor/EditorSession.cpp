#include "EditorSession.h"
#include "../core/Utility.h"
#include "../editor/ModFields.h"
#include "../shipyard/ShipHardware.h"
#include "../world/ShipRenderer.h"
#include <algorithm>
#include <iostream>

// ============================================================
// 右上角导航按钮（Open/Save/Save As）：同尺寸同配色，仅文字/回调不同
// ============================================================
namespace {
Button makeNavButton(const char* text, std::function<void()> cb) {
    Button b;
    b.setText(text);
    b.setSize(sf::Vector2f(160.f, 50.f));
    b.setColors(sf::Color(40, 70, 110, 220), sf::Color(55, 95, 150, 240),
                sf::Color(28, 48, 80, 255));
    b.setCallback(std::move(cb));
    return b;
}
}  // namespace

EditorSession::EditorSession()
    : m_titleText(getSharedFont(), "Ship Editor", 48)
    , m_hintText(getSharedFont(), "No ship files in data/ships/", 24)
    , m_statusText(getSharedFont(), "", 16)
    , m_promptLabel(getSharedFont(), "Save As — file name:", 22)
{
    m_titleText.setFillColor(sf::Color::White);
    m_hintText.setFillColor(sf::Color(160, 170, 190, 255));
    m_promptLabel.setFillColor(sf::Color(200, 210, 230, 255));

    // 状态（校验错误）
    m_statusText.setFillColor(sf::Color(255, 120, 120, 255));

    // ── 子编辑器错误提示 → 共享状态行 ──
    m_armor.setStatus([this](const std::string& s) { m_statusText.setString(s); });
    m_module.setStatus([this](const std::string& s) { m_statusText.setString(s); });

    // ── 模式切换按钮（护甲 / 模块）──
    m_modeArmorBtn.setText("Armor");
    m_modeArmorBtn.setSize(sf::Vector2f(130.f, 34.f));
    m_modeArmorBtn.setColors(sf::Color(40, 70, 110, 220), sf::Color(55, 95, 150, 240),
                             sf::Color(28, 48, 80, 255));
    m_modeArmorBtn.setCallback([this]() { switchMode(EditorMode::Armor); });
    m_modeModulesBtn.setText("Modules");
    m_modeModulesBtn.setSize(sf::Vector2f(130.f, 34.f));
    m_modeModulesBtn.setColors(sf::Color(40, 70, 110, 220), sf::Color(55, 95, 150, 240),
                               sf::Color(28, 48, 80, 255));
    m_modeModulesBtn.setCallback([this]() { switchMode(EditorMode::Modules); });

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

// ============================================================
// 文件列表
// ============================================================

void EditorSession::openFileList() {
    // ★ 重新打开文件列表 → 清空当前工作区（预览内容、选中态、文档数据、保存目标）
    m_shipLoaded   = false;
    m_selectedFile = -1;
    m_armorPreview.ClearGeometry();        // 彻底清几何，不留上一艘船
    m_shipDoc = ShipConfigIO::ShipDocument{};  // 连字符串池一起归零，不留旧数据
    m_currentPath.clear();
    m_armor.clear();                       // 清掉护甲编辑器的行控件
    m_module.clear();                      // 清掉模块编辑器（含选中模块/待执行操作）

    m_shipFiles = ShipFileIO::scanShips(kShipDir);

    // 重建文本行
    m_fileRows.clear();
    for (const auto& f : m_shipFiles)
        m_fileRows.emplace_back(getSharedFont(), sf::String(f), 24);

    // 列表点击区域：左栏标题下方，高 = 行数 × 行高
    m_listArea = sf::FloatRect(sf::Vector2f(50.f, 100.f),
                               sf::Vector2f(340.f, kRowH * static_cast<float>(m_shipFiles.size())));
    m_listVisible = true;
}

void EditorSession::loadShip(size_t idx) {
    if (idx >= m_shipFiles.size()) return;

    std::string path = std::string(kShipDir) + "/" + m_shipFiles[idx];
    std::string err;
    if (!ShipFileIO::load(m_shipDoc, path, &err)) {
        std::cerr << "[Editor] ship load failed: " << path << " : " << err << "\n";
        return;
    }

    m_shipLoaded   = true;
    m_selectedFile = static_cast<int>(idx);
    m_currentPath  = path;     // 保存目标 = 加载来源
    m_listVisible  = false;
    m_zoom         = 1.f;  // 新舰船重置缩放（与游戏初始一致）
    m_armor.clearSelection();  // 新舰船清空高亮（rebuild 会保留旧选中）

    m_armor.rebuild(m_shipDoc, m_winSize);    // 护甲编辑器：按 cfg 重建全部行控件 + 布局
    m_module.rebuild(m_shipDoc, m_winSize);   // 模块编辑器：选中首个模块（保持 m_mode 一致）
}

int EditorSession::hitTestFileList(sf::Vector2i pixel) const {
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

void EditorSession::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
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

    // ── 左面板编辑器（加载舰船后）──
    // 顺序：先按钮后输入框 → 点击按钮时已聚焦输入框先失焦提交（onBlur）。
    // 结构变更（护甲删层/删点/加层/加顶点；模块增删/槽位增删）延迟到本事件
    // 处理尾部执行，防迭代器失效。
    if (m_shipLoaded && !m_listVisible) {
        m_modeArmorBtn.handleEvent(event, window);
        m_modeModulesBtn.handleEvent(event, window);
        if (m_mode == EditorMode::Armor) m_armor.handleEvent(event, window);
        else                             m_module.handleEvent(event, window);
    }

    m_backButton.handleEvent(event, window);
    m_openButton.handleEvent(event, window);
    m_saveButton.handleEvent(event, window);
    m_saveAsButton.handleEvent(event, window);

    // 滚轮缩放（编辑器预览：放大上限放宽 5 倍，m_zoom 下限 0.2→0.04，等效 5x→25x 放大）
    if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mw->wheel == sf::Mouse::Wheel::Vertical) {
            m_zoom *= (mw->delta > 0) ? 0.9f : 1.1f;
            if (m_zoom < 0.04f) m_zoom = 0.04f;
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
    if (event.is<sf::Event::Resized>()) layoutForWindow(window);

    // ★ 子编辑器变更 → 预览重建（所有路径统一在此；未加载时 rebuildPreview 空转）
    if (m_armor.consumeNeedsPreview() || m_module.consumeNeedsPreview())
        rebuildPreview();
}

void EditorSession::update(float deltaTime) {
    (void)deltaTime;
}

// ============================================================
// 保存
// ============================================================

void EditorSession::saveCurrent(const std::string& path) {
    // 保存前同步推导量（储罐容量 / 反应堆容积 / 反应堆 hh=hw），保证 txt 与几何一致
    for (auto& M : m_shipDoc.cfg.modules) syncDerivedModule(M);

    std::string err;
    if (!ShipFileIO::save(m_shipDoc.cfg, path, &err)) {
        std::cerr << "[Editor] save failed: " << path << " : " << err << "\n";
        return;
    }
    m_currentPath = path;  // 保存目标与文件名同步
}

void EditorSession::beginSaveAs() {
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

void EditorSession::confirmSaveAs() {
    std::string name;
    if (!ShipFileIO::normalizeSaveName(m_inputBox.getText(), name)) {
        std::cerr << "[Editor] invalid file name: '" << m_inputBox.getText() << "'\n";
        return;  // 保持弹窗打开，让用户改正
    }
    saveCurrent(std::string(kShipDir) + "/" + name + ".txt");
    m_inputActive = false;  // 保存完成（含失败）都关弹窗
}

// ============================================================
// 预览 / 模式
// ============================================================

void EditorSession::rebuildPreview() {
    if (!m_shipLoaded) return;
    m_armorPreview.ClearGeometry();
    ShipHardware::BuildArmorGeometry(m_armorPreview, m_shipDoc.cfg);

    // 刷新每层重量标签
    m_armor.updateWeightLabels(m_shipDoc);
}

void EditorSession::switchMode(EditorMode mode) {
    if (m_mode == mode || !m_shipLoaded) return;
    m_mode = mode;
    m_statusText.setString("");
    if (mode == EditorMode::Armor) m_armor.rebuild(m_shipDoc, m_winSize);
    else                           m_module.rebuild(m_shipDoc, m_winSize);
}

// ============================================================
// 渲染
// ============================================================

void EditorSession::render(sf::RenderWindow& window) {
    sf::Vector2u vs = window.getSize();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                          {static_cast<float>(vs.x), static_cast<float>(vs.y)})));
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
        // 模块模式: 预览只高亮当前编辑模块(黄绿提亮,复用模块填充/甲带换色)。
        // 装甲模式: 预览高亮多选层。两种模式互斥,模块板不走层高亮(layerId 不可靠)。
        std::vector<int> selMods, emptyLayers;
        if (m_mode == EditorMode::Modules && m_module.selectedModule() >= 0)
            selMods.push_back(m_module.selectedModule());
        const std::vector<int>& selLayers =
            (m_mode == EditorMode::Armor) ? m_armor.selectedLayers() : emptyLayers;
        ShipRenderer::draw(window, m_armorPreview, selLayers, selMods);
        window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                              {static_cast<float>(vs.x), static_cast<float>(vs.y)})));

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

    // ── 左面板编辑器（加载舰船后）──
    if (m_shipLoaded && !m_listVisible) {
        m_modeArmorBtn.render(window);
        m_modeModulesBtn.render(window);
        if (m_mode == EditorMode::Armor) m_armor.render(window);
        else                             m_module.render(window);
        // 状态行：位置取当前子编辑器内容底部（不越过 Back）
        const float sy = (m_mode == EditorMode::Armor) ? m_armor.statusY() : m_module.statusY();
        m_statusText.setPosition({kPanelX + 4.f, sy});
        window.draw(m_statusText);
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

void EditorSession::layoutForWindow(const sf::RenderWindow& window) {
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

    // ── 模式切换按钮（左面板顶部）──
    m_modeArmorBtn.setPosition({kPanelX, kModeTop});
    m_modeModulesBtn.setPosition({kPanelX + 138.f, kModeTop});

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

    // ── 左面板子编辑器重排（resize 后行控件跟随窗口，未加载时为空操作）──
    m_armor.layout(sf::Vector2f(w, h));
    m_module.layout(sf::Vector2f(w, h));
}
