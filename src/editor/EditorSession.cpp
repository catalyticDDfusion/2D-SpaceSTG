#include "EditorSession.h"
#include "EditorTheme.h"
#include "../core/Utility.h"
#include "../ui/UiTheme.h"
#include "../editor/ModFields.h"
#include "../shipyard/ModuleDefIO.h"
#include "../shipyard/ModuleRegistry.h"
#include "../shipyard/ShipHardware.h"
#include "../shipyard/ValueParse.h"
#include "../world/ShipRenderer.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

// ============================================================
// 右上角导航按钮（Open/Save/Save As）：同尺寸同配色，仅文字/回调不同
// ============================================================
namespace {
Button makeNavButton(const std::string& text, std::function<void()> cb) {
    Button b;
    b.setText(text);
    b.setTextSize(16);
    b.setSize(sf::Vector2f(160.f, 42.f));
    b.setGhost(true);
    b.setColors(EditorTheme::paper(52), EditorTheme::paper(236), EditorTheme::paper(170));
    b.setCallback(std::move(cb));
    return b;
}

// 世界包围盒 → 预览区视图（保持宽高比，留 pad 边距）
sf::View fitViewToBounds(const sf::FloatRect& world, const sf::FloatRect& area,
                         const sf::Vector2u& win, float pad) {
    const float bw = std::max(world.size.x, 1e-3f);
    const float bh = std::max(world.size.y, 1e-3f);
    const float z = std::min(area.size.x / (bw * pad), area.size.y / (bh * pad));
    const sf::Vector2f c{world.position.x + bw * 0.5f, world.position.y + bh * 0.5f};
    sf::View v(sf::FloatRect({c.x - area.size.x * 0.5f / z,
                              c.y - area.size.y * 0.5f / z},
                             {area.size.x / z, area.size.y / z}));
    v.setViewport(sf::FloatRect({area.position.x / static_cast<float>(win.x),
                                 area.position.y / static_cast<float>(win.y)},
                                {area.size.x / static_cast<float>(win.x),
                                 area.size.y / static_cast<float>(win.y)}));
    return v;
}

std::string fileStem(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) name.resize(dot);
    return name;
}

// 收集一个舰船文件里全部 [mount] module = "<id>" 引用。
// ★ 故意用文本扫描而非 ShipFileIO::load：已经悬空的引用也要算"仍被引用"——
//   "新建时把仍被引用的 id 视为已占用"这条规则就靠它兜住。
std::vector<std::string> mountRefsIn(const std::string& path) {
    std::vector<std::string> out;
    std::ifstream in(path);
    if (!in) return out;
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        const size_t b = k.find_first_not_of(" \t");
        if (b == std::string::npos) continue;          // 纯空白行
        k = k.substr(b, k.find_last_not_of(" \t") - b + 1);
        if (k != "module") continue;                   // 只认 [mount] 的 module 键
        std::string v;
        if (!ValueParse::parseString(line.substr(eq + 1), v) || v.empty()) continue;
        out.push_back(v);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::string lowerCopy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// 显示名 → 唯一文件路径。文件名不参与身份（引用键是文件里的 id），
// 这里只保证不覆盖别的定义：撞名就追加 " (2)"、" (3)"…（keepPath = 当前文件，不算撞）。
std::string uniqueModulePath(const std::string& name, const std::string& keepPath) {
    std::string path = ModuleDefIO::pathForName(name);
    if (path.empty()) return path;
    std::error_code ec;
    if (path == keepPath || !std::filesystem::exists(path, ec)) return path;
    for (int n = 2; n < 1000; ++n) {
        std::string alt = ModuleDefIO::pathForName(name + " (" + std::to_string(n) + ")");
        if (alt.empty()) break;
        if (alt == keepPath || !std::filesystem::exists(alt, ec)) return alt;
    }
    return path;
}
}  // namespace

EditorSession::EditorSession()
{
    m_titleText.setText("SHIP EDITOR");
    m_titleText.setCharacterSize(38);
    m_titleText.setLetterSpacing(1.08f);
    m_titleText.setColor(EditorTheme::paper(240));

    m_subtitleText.setText("CONFIGURATION  /  LIVE PREVIEW");
    m_subtitleText.setCharacterSize(12);
    m_subtitleText.setLetterSpacing(1.6f);
    m_subtitleText.setColor(EditorTheme::paper(100));

    m_hintText.setText("NO FILES IN THIS DIRECTORY");
    m_hintText.setCharacterSize(15);
    m_hintText.setLetterSpacing(1.05f);
    m_hintText.setColor(EditorTheme::paper(120));

    m_statusText.setCharacterSize(14);
    m_statusText.setLetterSpacing(1.05f);
    m_statusText.setColor(EditorTheme::paper(170));

    m_libHintText.setText("OPEN A DEFINITION FROM data/modules/");
    m_libHintText.setCharacterSize(15);
    m_libHintText.setLetterSpacing(1.1f);
    m_libHintText.setColor(EditorTheme::paper(120));

    m_promptLabel.setText("SAVE AS  /  FILE NAME");
    m_promptLabel.setCharacterSize(15);
    m_promptLabel.setLetterSpacing(1.5f);
    m_promptLabel.setColor(EditorTheme::paper(150));

    m_confirmText.setCharacterSize(16);
    m_confirmText.setLetterSpacing(1.05f);
    m_confirmText.setColor(EditorTheme::paper(210));

    m_previewTag.setText("LIVE PREVIEW");
    m_previewTag.setCharacterSize(12);
    m_previewTag.setLetterSpacing(2.1f);
    m_previewTag.setColor(EditorTheme::paper(88));

    m_previewInfo.setCharacterSize(16);
    m_previewInfo.setLetterSpacing(1.05f);
    m_previewInfo.setColor(EditorTheme::paper(220));

    m_scaleText.setCharacterSize(14);
    m_scaleText.setLetterSpacing(1.2f);
    m_scaleText.setColor(EditorTheme::paper(140));

    m_armor.setStatus([this](const std::string& s) { m_statusText.setText(s); });
    m_module.setStatus([this](const std::string& s) { m_statusText.setText(s); });
    m_canvas.setStatus([this](const std::string& s) { m_statusText.setText(s); });
    m_canvas.setOnSelectModule([this](int mi) {
        if (m_mode == EditorMode::Mount) m_module.selectModule(mi);
    });
    m_canvas.setOnModuleEdited([this]() {
        // 拖动结束：把 cx/cy/rotation 的文本框刷新到最新值（拖动中不重建，避免抖动）
        if (m_mode == EditorMode::Mount && m_shipLoaded) m_module.rebuild(m_shipDoc, m_winSize);
    });
    // 单步撤回：三个编辑入口在写 cfg 前统一记一份快照
    m_armor.setOnBeforeChange([this]() { pushUndo(); });
    m_module.setOnBeforeChange([this]() { pushUndo(); });
    m_canvas.setOnBeforeChange([this]() { pushUndo(); });

    auto setupModeBtn = [](Button& b, const char* text) {
        b.setText(text);
        b.setTextSize(15);
        b.setSize(sf::Vector2f(112.f, 34.f));
        b.setGhost(true);
        b.setColors(EditorTheme::paper(52), EditorTheme::paper(236), EditorTheme::paper(170));
    };
    setupModeBtn(m_modeArmorBtn, "ARMOR");
    m_modeArmorBtn.setCallback([this]() { switchMode(EditorMode::Armor); });
    setupModeBtn(m_modeMountBtn, "MOUNTS");
    m_modeMountBtn.setCallback([this]() { switchMode(EditorMode::Mount); });

    m_backButton.setText("BACK");
    m_backButton.setTextSize(15);
    m_backButton.setSize(sf::Vector2f(130.f, 40.f));
    m_backButton.setGhost(true);
    m_backButton.setColors(EditorTheme::paper(52), EditorTheme::paper(236), EditorTheme::paper(170));
    m_backButton.setCallback([this]() { if (m_onBack) m_onBack(); });

    // 右上角三个按钮：Save As / Save / Open
    m_openButton = makeNavButton("OPEN", [this]() { openFileList(); });
    m_saveButton = makeNavButton("SAVE", [this]() {
        if (!hasDoc()) return;
        if (m_mode == EditorMode::Library) {
            if (m_libDoc.cfg.modules.empty()) return;
            const char* nm = m_libDoc.cfg.modules.front().geom.name;
            saveCurrent(uniqueModulePath(nm ? nm : "", m_libPath));
            return;
        }
        if (m_currentPath.empty()) { beginSaveAs(); return; }
        saveCurrent(m_currentPath);
    });
    m_saveAsButton = makeNavButton("SAVE AS", [this]() {
        if (hasDoc()) beginSaveAs();
    });

    // 模块库专属：新建定义文件 / 删除当前定义文件（仅 Library 模式绘制与响应）
    m_newModButton = makeNavButton("NEW", [this]() { newModule(); });
    m_delModButton = makeNavButton("DEL", [this]() { beginDeleteModule(); });
    m_delModButton.setColors(EditorTheme::danger(70), EditorTheme::danger(220),
                             EditorTheme::danger(150));

    m_okButton.setText("OK");
    m_okButton.setTextSize(14);
    m_okButton.setSize(sf::Vector2f(116.f, 36.f));
    m_okButton.setGhost(true);
    m_okButton.setColors(EditorTheme::paper(70), EditorTheme::paper(240), EditorTheme::paper(170));
    m_okButton.setCallback([this]() {
        if (m_modalKind == ModalKind::ConfirmDelete) confirmDeleteModule();
        else                                         confirmSaveAs();
    });

    m_cancelButton.setText("CANCEL");
    m_cancelButton.setTextSize(14);
    m_cancelButton.setSize(sf::Vector2f(116.f, 36.f));
    m_cancelButton.setGhost(true);
    m_cancelButton.setColors(EditorTheme::paper(46), EditorTheme::paper(210), EditorTheme::paper(160));
    m_cancelButton.setCallback([this]() { m_modalKind = ModalKind::None; });

    m_promptPanel.setFillColor(sf::Color(8, 9, 11, 246));
    m_promptPanel.setOutlineThickness(1.f);
    m_promptPanel.setOutlineColor(EditorTheme::paper(70));

    m_inputBox.setSize(sf::Vector2f(420.f, 44.f));  // 实际尺寸在 layoutForWindow 覆盖
    m_inputBox.setBorderThickness(1.f);
    m_inputBox.setBorderColor(EditorTheme::paper(80));
    m_inputBox.setFillColor(EditorTheme::INPUT_FILL);
    m_inputBox.setTextColor(EditorTheme::paper(230));
    m_inputBox.setOnConfirm([this]() {
        if (m_modalKind == ModalKind::SaveAs) confirmSaveAs();
    });

}

void EditorSession::openFileList() {
    m_listMode = m_mode;
    clearUndo();   // 即将重置文档/字符串池，旧快照里的 const char* 会失效
    const bool lib = (m_listMode == EditorMode::Library);

    // ★ 重新打开文件列表 → 清空当前工作区（预览内容、选中态、文档数据、保存目标）
    m_selectedFile = -1;
    m_canvas.setDocument(nullptr);         // 画布不得持有即将析构/复位的文档
    m_module.clear();                      // 清掉模块编辑器（含选中模块/待执行操作）
    if (lib) {
        m_libLoaded = false;
        m_libDoc = ShipConfigIO::ShipDocument{};   // 连字符串池一起归零
        m_libPath.clear();
        m_modulePreview.ClearGeometry();
    } else {
        m_shipLoaded = false;
        m_shipDoc = ShipConfigIO::ShipDocument{};  // 连字符串池一起归零，不留旧数据
        m_currentPath.clear();
        m_armorPreview.ClearGeometry();        // 彻底清几何，不留上一艘船
        m_armor.clear();                       // 清掉护甲编辑器的行控件
    }

    m_shipFiles = lib ? ModuleDefIO::scan(kModuleDir) : ShipFileIO::scanShips(kShipDir);

    m_fileRows.clear();
    for (const auto& f : m_shipFiles) {
        std::string label = f;
        if (lib) {
            std::string nm = ModuleDefIO::readName(std::string(kModuleDir) + "/" + f);
            if (!nm.empty()) label = nm;
        }
        TextRender row;
        row.setText(label);
        row.setCharacterSize(20);
        row.setLetterSpacing(1.05f);
        m_fileRows.push_back(std::move(row));
    }

    // 列表点击区域：左栏标题下方，高 = 行数 × 行高
    m_listArea = sf::FloatRect(sf::Vector2f(50.f, 104.f),
                               sf::Vector2f(340.f, kRowH * static_cast<float>(m_shipFiles.size())));
    m_listVisible = true;
}

void EditorSession::loadFromList(size_t idx) {
    if (idx >= m_shipFiles.size()) return;
    clearUndo();   // 载入会重置 cfg/strings，旧快照必须丢弃

    if (m_listMode == EditorMode::Library) {
        const std::string path = std::string(kModuleDir) + "/" + m_shipFiles[idx];
        std::string err;
        // ★ 直接读入成员文档（load 内部复位 cfg/strings）→ 模块指针指向池内，无悬垂
        if (!ShipConfigIO::load(m_libDoc, path, &err)) {
            std::cerr << "[Editor] definition load failed: " << path << " : " << err << "\n";
            m_statusText.setText(err);
            return;
        }
        if (m_libDoc.cfg.modules.size() != 1) {
            std::cerr << "[Editor] definition must contain exactly one [module]: " << path << "\n";
            m_statusText.setText("definition must contain exactly one [module]");
            return;
        }
        // ★ 补齐 id/name：缺 id 时回落到文件名主干。
        //   不补的话 geom.id 是 nullptr，保存会失败、挂载解析也查不到这个定义。
        if (!ModuleDefIO::fillIdentity(m_libDoc.cfg.modules.front(), m_libDoc, path, &err)) {
            std::cerr << "[Editor] definition identity failed: " << path << " : " << err << "\n";
            m_statusText.setText(err);
            return;
        }
        m_libLoaded    = true;
        m_selectedFile = static_cast<int>(idx);
        m_libPath      = path;
        m_listVisible  = false;
        m_canvas.setDocument(nullptr);   // 模块库无舰船画布
        m_module.setMode(ModEditMode::Def);
        m_module.rebuild(m_libDoc, m_winSize);
        rebuildPreview();                // 模块库：构建单模块预览几何
        m_statusText.setText("");
        return;
    }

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
    m_armor.clearSelection();  // 新舰船清空高亮（rebuild 会保留旧选中）

    m_armor.rebuild(m_shipDoc, m_winSize);    // 护甲编辑器：按 cfg 重建全部行控件 + 布局
    m_module.setMode(ModEditMode::Mount);
    m_module.rebuild(m_shipDoc, m_winSize);   // 挂载编辑器：选中首个挂载
    m_canvas.setDocument(&m_shipDoc);
    m_canvas.setMode(m_mode == EditorMode::Mount ? EditorCanvas::Mode::Mount
                                                 : EditorCanvas::Mode::Armor);
    rebuildPreview();                         // 新舰船 → 预览装甲
    m_canvas.fitToDocument(m_previewArea);    // 相机落到整船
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

bool EditorSession::inCanvasArea(sf::Vector2i pixel) const {
    if (m_listVisible || !m_shipLoaded || m_mode == EditorMode::Library) return false;
    if (pixel.x < static_cast<int>(kPreviewLeft)) return false;
    if (pixel.y < static_cast<int>(kCanvasTop)) return false;   // 让开顶栏按钮
    if (pixel.y > static_cast<int>(m_winSize.y)) return false;
    return true;
}

void EditorSession::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    if (modalOpen()) {
        m_okButton.handleEvent(event, window);
        m_cancelButton.handleEvent(event, window);
        if (m_modalKind == ModalKind::SaveAs) m_inputBox.handleEvent(event, window);
        if (const auto* kp = event.getIf<sf::Event::KeyPressed>())
            if (kp->code == sf::Keyboard::Key::Escape)
                m_modalKind = ModalKind::None;
        return;
    }

    // ── Ctrl+Z：单步撤回（在面板/画布处理之前吞掉，输入框聚焦时也能撤掉刚输入的字段）──
    if (const auto* kp = event.getIf<sf::Event::KeyPressed>()) {
        if (kp->code == sf::Keyboard::Key::Z &&
            (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LControl) ||
             sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RControl)) &&
            !m_listVisible && m_shipLoaded && m_mode != EditorMode::Library) {
            undoLastChange();
            return;
        }
    }

    // 本次事件前是否有输入框/下拉占用：画布按压先让它们失焦/关闭，不抢同一次点击。
    const bool uiHadInput = m_armor.isEditingText() || m_module.isEditingText();

    // ── 左面板编辑器（当前模式有文档时）──
    // 顺序：先按钮后输入框 → 点击按钮时已聚焦输入框先失焦提交（onBlur）。
    // 结构变更（护甲删层/删点/加层/加顶点；模块增删/槽位增删/换定义）延迟到本事件
    // 处理尾部执行，防迭代器失效。
    if (!m_listVisible) {
        if (m_kind == EditorKind::Ship) {   // 页签只属于舰船编辑器
            m_modeArmorBtn.handleEvent(event, window);
            m_modeMountBtn.handleEvent(event, window);
        }
        if (m_mode == EditorMode::Armor)      m_armor.handleEvent(event, window);
        else if (hasDoc())                    m_module.handleEvent(event, window);
    }

    m_backButton.handleEvent(event, window);
    m_openButton.handleEvent(event, window);
    m_saveButton.handleEvent(event, window);
    m_saveAsButton.handleEvent(event, window);
    if (m_mode == EditorMode::Library) {   // 模块库专属：新建 / 删除定义文件
        m_newModButton.handleEvent(event, window);
        m_delModButton.handleEvent(event, window);
    }

    // ── 预览画布：缩放 / 键 / 鼠标（面板与顶栏区域不转发按压）──
    if (!m_listVisible && m_shipLoaded && m_mode != EditorMode::Library) {
        const int active = (m_mode == EditorMode::Armor) ? m_armor.activeLayer() : -1;

        if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
            if (mw->wheel == sf::Mouse::Wheel::Vertical) {
                const sf::Vector2i pos(mw->position.x, mw->position.y);
                if (inCanvasArea(pos))
                    m_canvas.zoomAt({static_cast<float>(pos.x), static_cast<float>(pos.y)},
                                    mw->delta, m_previewArea);
            }
        }

        if (event.is<sf::Event::KeyPressed>() &&
            !m_armor.isEditingText() && !m_module.isEditingText())
            m_canvas.handleKey(event, active);

        if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (!uiHadInput && inCanvasArea(sf::Vector2i(mb->position.x, mb->position.y)))
                m_canvas.handleMouse(event, m_previewArea, active);
        } else if (event.is<sf::Event::MouseMoved>() ||
                   event.is<sf::Event::MouseButtonReleased>()) {
            m_canvas.handleMouse(event, m_previewArea, active);
        }
    }

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left && m_listVisible) {
            sf::Vector2i pixel(mb->position.x, mb->position.y);
            int idx = hitTestFileList(pixel);
            if (idx >= 0) loadFromList(static_cast<size_t>(idx));
        }
    }

    if (event.is<sf::Event::Resized>()) layoutForWindow(window);

    // ★ 子编辑器 / 画布变更 → 预览重建（所有路径统一在此；未加载时 rebuildPreview 空转）
    if (m_armor.consumeNeedsPreview() || m_module.consumeNeedsPreview() ||
        m_canvas.consumeNeedsPreview())
        rebuildPreview();
}

void EditorSession::update(float deltaTime) {
    (void)deltaTime;
}

void EditorSession::saveCurrent(const std::string& path) {
    std::string err;
    if (m_mode == EditorMode::Library) {
        if (m_libDoc.cfg.modules.empty()) return;
        ShipModule& M = m_libDoc.cfg.modules.front();
        syncDerivedModule(M);
        if (!ModuleDefIO::save(M, path, &err)) {
            std::cerr << "[Editor] definition save failed: " << path << " : " << err << "\n";
            m_statusText.setText(err);
            return;
        }
        if (!m_libPath.empty() && m_libPath != path) {
            std::error_code ec;
            std::filesystem::remove(m_libPath, ec);
        }
        m_libPath = path;
        ModuleRegistry::reload();   // 定义变了 → 挂载解析取到新值
        return;
    }

    for (auto& M : m_shipDoc.cfg.modules) syncDerivedModule(M);

    if (!ShipFileIO::save(m_shipDoc.cfg, path, &err)) {
        std::cerr << "[Editor] save failed: " << path << " : " << err << "\n";
        return;
    }
    m_currentPath = path;  // 保存目标与文件名同步
}

void EditorSession::beginSaveAs() {
    if (!hasDoc()) return;

    // 预填：模块库填当前显示名（弹窗改的是显示名，不是文件路径）；舰船填当前文件名
    const std::string& cur = (m_mode == EditorMode::Library) ? m_libPath : m_currentPath;
    std::string base;
    if (m_mode == EditorMode::Library) {
        if (!m_libDoc.cfg.modules.empty()) {
            const char* nm = m_libDoc.cfg.modules.front().geom.name;
            if (nm && *nm) base = nm;
        }
    }
    if (base.empty() && !cur.empty()) {
        size_t slash = cur.find_last_of("/\\");
        base = cur.substr(slash == std::string::npos ? 0 : slash + 1);
        if (m_mode == EditorMode::Library && base.size() > 4 &&
            base.compare(base.size() - 4, 4, ".txt") == 0)
            base.erase(base.size() - 4);
    }
    m_inputBox.setText(base);
    m_inputBox.setFocused(true);  // 打开弹窗即聚焦，可直接输入
    m_okButton.setText("OK");     // beginDeleteModule 会把它改成 "DELETE"，这里复位
    m_okButton.setColors(EditorTheme::paper(70), EditorTheme::paper(240), EditorTheme::paper(170));
    m_modalKind = ModalKind::SaveAs;
}

void EditorSession::confirmSaveAs() {
    std::string name;
    if (!ShipFileIO::normalizeSaveName(m_inputBox.getText(), name)) {
        std::cerr << "[Editor] invalid file name: '" << m_inputBox.getText() << "'\n";
        return;  // 保持弹窗打开，让用户改正
    }
    if (m_mode == EditorMode::Library) {
        if (!m_libDoc.cfg.modules.empty()) {
            m_libDoc.cfg.modules.front().geom.name = dupString(m_libDoc, name);
            saveCurrent(uniqueModulePath(name, m_libPath));
        }
    } else {
        saveCurrent(std::string(kShipDir) + "/" + name + ".txt");
    }
    m_modalKind = ModalKind::None;  // 保存完成（含失败）都关弹窗
}

std::vector<std::string> EditorSession::referencedModuleIds() const {
    std::vector<std::string> out;
    for (const auto& f : ShipFileIO::scanShips(kShipDir)) {
        for (const auto& id : mountRefsIn(std::string(kShipDir) + "/" + f))
            out.push_back(id);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::vector<std::string> EditorSession::shipsReferencing(const std::string& id) const {
    std::vector<std::string> out;
    for (const auto& f : ShipFileIO::scanShips(kShipDir)) {
        const auto refs = mountRefsIn(std::string(kShipDir) + "/" + f);
        if (std::find(refs.begin(), refs.end(), id) != refs.end()) out.push_back(f);
    }
    return out;
}

// 从 slug 派生唯一 id：小写；非字母数字 → '_'；空 → "module"。
// 已占用则扫 <slug>_<n> 取 max(n)+1 —— ★ 递增不复用，不填空缺。
// 为什么"不复用"很关键：删掉被引用的 id 后，引用它的舰船会**响亮地**加载失败；
// 若新模块捡回同一个 id，那艘船就会**静默地**绑到一个完全不同的模块上。
std::string EditorSession::genModuleId(const std::string& baseSlug) const {
    std::string slug;
    for (char ch : baseSlug) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u)) slug += static_cast<char>(std::tolower(u));
        else if (!slug.empty() && slug.back() != '_') slug += '_';
    }
    while (!slug.empty() && slug.back() == '_') slug.pop_back();
    if (slug.empty()) slug = "module";

    ModuleRegistry::reload();   // 目录可能被外部改过 → 重扫拿最新 id（文件名不再参与身份）
    std::vector<std::string> taken;
    for (const auto& id : ModuleRegistry::ids()) taken.push_back(lowerCopy(id));
    for (const auto& id : referencedModuleIds()) taken.push_back(lowerCopy(id));

    if (std::find(taken.begin(), taken.end(), slug) == taken.end()) return slug;

    // slug 本身被占用 → 它算作 _1 的占用者，所以下一个从 _2 起
    const std::string prefix = slug + "_";
    int maxN = 1;
    for (const auto& t : taken) {
        if (t.size() <= prefix.size() || t.compare(0, prefix.size(), prefix) != 0) continue;
        const std::string num = t.substr(prefix.size());
        if (num.find_first_not_of("0123456789") != std::string::npos) continue;
        maxN = std::max(maxN, std::atoi(num.c_str()));
    }
    return prefix + std::to_string(maxN + 1);
}

void EditorSession::newModule() {
    if (m_mode != EditorMode::Library) return;

    const std::string id = genModuleId("NewModule");     // 唯一引用键（与文件名无关）
    // 文件落在显示名上；撞名自动加后缀，显示名跟着走（两者保持可辨认）
    const std::string path = uniqueModulePath("New Module", "");
    if (path.empty()) return;
    const std::string fname = std::filesystem::path(path).filename().string();
    const std::string name  = std::filesystem::path(path).stem().string();

    // 默认定义：Hull 角色（不带载荷，避免角色/载荷校验），与 +Module 的默认值一致。
    // id/name 是局部量，save() 立即写出，无需驻留。
    ShipModule m;
    m.geom.id        = id.c_str();
    m.geom.name      = name.c_str();
    m.geom.shape     = ModuleShape::Rect;
    m.geom.cx        = 0.f;
    m.geom.cy        = 0.f;
    m.geom.hw        = 4.f;
    m.geom.hh        = 4.f;
    m.geom.bottomHW  = 0.f;
    m.geom.material  = &Materials::STEEL;
    m.geom.thickness = 0.05f;
    m.geom.color     = sf::Color(200, 200, 200);
    m.geom.type      = ModuleType::Structure;
    m.role           = ModuleRole::Hull;

    std::string err;
    if (!ModuleDefIO::save(m, path, &err)) {
        std::cerr << "[Editor] new module failed: " << path << " : " << err << "\n";
        m_statusText.setText("New module failed: " + err);
        return;
    }

    ModuleRegistry::reload();   // 新定义 → 挂载下拉立刻可见
    openFileList();             // 重扫（会清掉当前文档与选中态）
    auto it = std::find(m_shipFiles.begin(), m_shipFiles.end(), fname);
    if (it != m_shipFiles.end())
        loadFromList(static_cast<size_t>(it - m_shipFiles.begin()));
    m_statusText.setText("Created " + fname);
}

void EditorSession::beginDeleteModule() {
    if (m_mode != EditorMode::Library || !m_libLoaded || m_libPath.empty()) return;

    const std::string fname = std::filesystem::path(m_libPath).filename().string();
    const char* idp = m_libDoc.cfg.modules.empty() ? nullptr : m_libDoc.cfg.modules.front().geom.id;
    const std::vector<std::string> refs = (idp && *idp) ? shipsReferencing(idp)
                                                        : std::vector<std::string>{};

    // 删文件是真实的运行时破坏：引用它的舰船会在 PlayingState 加载时整艘被跳过，
    // 所以把引用数直接写进确认文案，而不是留一句泛泛的"确定吗"。
    std::string msg = "Delete " + fname + " ?";
    if (refs.empty())
        msg += "   (no ship references it)";
    else
        msg += "   WARNING: " + std::to_string(refs.size()) + " ship(s) still use it";

    m_confirmText.setText(msg);
    m_confirmText.setColor(EditorTheme::danger(225));
    m_okButton.setText("DELETE");
    m_okButton.setColors(EditorTheme::danger(80), EditorTheme::danger(225), EditorTheme::danger(150));
    m_modalKind = ModalKind::ConfirmDelete;
}

void EditorSession::confirmDeleteModule() {
    m_modalKind = ModalKind::None;
    if (!m_libLoaded || m_libPath.empty()) return;

    const std::string fname = std::filesystem::path(m_libPath).filename().string();
    std::error_code ec;
    if (!std::filesystem::remove(m_libPath, ec) || ec) {
        std::cerr << "[Editor] delete failed: " << m_libPath << " : " << ec.message() << "\n";
        m_statusText.setText("Delete failed: " + ec.message());
        return;
    }

    ModuleRegistry::reload();
    openFileList();             // 清空文档 + 重扫列表（被删的行随之消失）
    m_selectedFile = -1;
    m_statusText.setText("Deleted " + fname);
}

// ── 单步撤回：操作前抄 cfg；Ctrl+Z 还原后重建面板/预览 ──
// ★ 只快照 cfg，不拷贝 ShipDocument 的 strings：cfg 里的 const char* 仍指向当前
//   文档的字符串池（deque push 不失效）；还原时也只赋 cfg，绝不整份替换文档。
void EditorSession::pushUndo() {
    if (!m_shipLoaded || m_mode == EditorMode::Library) return;
    m_undo = m_shipDoc.cfg;
}

void EditorSession::undoLastChange() {
    if (!m_shipLoaded || m_mode == EditorMode::Library) return;

    // 正在编辑的字段先落盘；它若真改了，会推一份“改动前”快照，随后正好被撤掉。
    if (m_mode == EditorMode::Armor) m_armor.commitFocused();
    else                             m_module.commitFocused();
    if (!m_undo) return;

    m_shipDoc.cfg = *m_undo;   // cfg-only：保留 strings 池
    m_undo.reset();

    m_canvas.setDocument(&m_shipDoc);   // 重置链/选中/拖动；相机中心与缩放保留
    rebuildActiveEditor();              // 先重建面板（会重新生成层/模块行控件）
    rebuildPreview();                   // 再重建预览 + 每层质量标签
    m_armor.consumeNeedsPreview();
    m_module.consumeNeedsPreview();
    m_canvas.consumeNeedsPreview();
    m_statusText.setText("Undo");
}

void EditorSession::rebuildPreview() {
    if (m_mode == EditorMode::Library) {
        m_modulePreview.ClearGeometry();
        if (!m_libLoaded || m_libDoc.cfg.modules.empty()) return;
        // 预览约定：本体竖直；炮塔朝右由 render 里的 BarrelRenderInfo 负责。
        ModuleSpec g = m_libDoc.cfg.modules.front().geom;
        g.cx = 0.f;
        g.cy = 0.f;
        g.rotation_deg = 0.f;
        m_modulePreview.SetBlockWidth(ShipHardware::kBlockW_m);
        m_modulePreview.SetSegmentLen(ShipHardware::kSegLen_m);
        m_modulePreview.BuildModules(std::vector<ModuleSpec>{g});
        return;
    }
    if (!m_shipLoaded) return;
    m_armorPreview.ClearGeometry();
    ShipHardware::BuildArmorGeometry(m_armorPreview, m_shipDoc.cfg);

    // 刷新每层重量标签（用预览甲片表，与运行时质量同口径）
    m_armor.updateWeightLabels(m_shipDoc, m_armorPreview.GetPlates());
}

void EditorSession::rebuildActiveEditor() {
    switch (m_mode) {
    case EditorMode::Armor:   m_armor.rebuild(m_shipDoc, m_winSize); break;
    case EditorMode::Mount:   m_module.setMode(ModEditMode::Mount);
                              m_module.rebuild(m_shipDoc, m_winSize); break;
    case EditorMode::Library: m_module.setMode(ModEditMode::Def);
                              m_module.rebuild(m_libDoc, m_winSize); break;
    }
}

void EditorSession::setKind(EditorKind k) {
    clearUndo();
    m_kind = k;
    m_titleText.setText(k == EditorKind::Module ? "MODULE EDITOR" : "SHIP EDITOR");
    m_subtitleText.setText(k == EditorKind::Module
                               ? "DEFINITION  /  LIVE PREVIEW"
                               : "CONFIGURATION  /  LIVE PREVIEW");
    // 种类决定唯一模式：舰船 = 护甲（可切挂载）；模块 = 模块库（无页签）
    m_mode = (k == EditorKind::Module) ? EditorMode::Library : EditorMode::Armor;
    m_statusText.setText("");
    m_module.clear();
    if (k == EditorKind::Module) {
        m_canvas.setDocument(nullptr);
        m_modulePreview.ClearGeometry();
    }
    m_canvas.setMode(k == EditorKind::Module ? EditorCanvas::Mode::Mount
                                             : EditorCanvas::Mode::Armor);
    rebuildActiveEditor();
}

void EditorSession::switchMode(EditorMode mode) {
    if (m_mode == mode) return;
    if (m_kind != EditorKind::Ship || mode == EditorMode::Library) return;
    m_mode = mode;
    m_statusText.setText("");
    // 切走的那一页要销毁行控件：否则隐藏的输入框仍 isFocused，画布按键/按压会被永久门控。
    // 销毁前先失焦提交，避免正在编辑的字段被直接丢弃。
    if (mode == EditorMode::Mount) { m_armor.commitFocused(); m_armor.clear(); }
    else                           { m_module.commitFocused(); m_module.clear(); }
    m_canvas.setMode(mode == EditorMode::Mount ? EditorCanvas::Mode::Mount
                                               : EditorCanvas::Mode::Armor);
    rebuildActiveEditor();
    if (m_shipLoaded && mode != EditorMode::Library) rebuildPreview();
}

void EditorSession::render(sf::RenderWindow& window) {
    const sf::Vector2u vs = window.getSize();
    const float w = static_cast<float>(vs.x);
    const float h = static_cast<float>(vs.y);
    const sf::View screenView(sf::FloatRect({0.f, 0.f}, {w, h}));
    window.setView(screenView);

    EditorTheme::drawBackdrop(window);

    // 左栏底 + 预览区底（发丝线分隔，不用彩色块）
    const float leftH = std::max(40.f, h - 198.f);
    EditorTheme::drawPanel(window, sf::FloatRect({28.f, 94.f}, {402.f, leftH}),
                           EditorTheme::PANEL_FILL, 24);
    sf::RectangleShape pbg(m_previewArea.size);
    pbg.setPosition(m_previewArea.position);
    pbg.setFillColor(EditorTheme::PREVIEW_FILL);
    window.draw(pbg);

    // 标题区：主页式大标题 + 字距小标 + 发丝线
    m_titleText.draw(window);
    m_subtitleText.draw(window);
    UiTheme::drawHLine(window, kPanelX, kPreviewLeft - 20.f, 90.f,
                       EditorTheme::paper(40), 1.f);

    // ── 预览内容 ──
    float previewPxPerM = 0.f;
    if (m_shipLoaded && m_mode != EditorMode::Library) {
        // 预览视图：相机中心/缩放由画布维护（轮缩放绕光标、MMB 平移、载入时 fit）
        window.setView(m_canvas.makeView(m_previewArea, vs));
        // 模块模式: 预览只高亮当前编辑模块; 装甲模式: 高亮多选层。
        // ★ 储罐组占展开后的一整段 moduleId ⇒ 按展开区间整排一起亮（非罐组恒 1 个）。
        std::vector<int> selMods, emptyLayers;
        if (m_mode == EditorMode::Mount && m_module.selectedModule() >= 0) {
            int start = 0, count = 1;
            ShipHardware::ExpandedModuleRange(m_shipDoc.cfg, m_module.selectedModule(),
                                              start, count);
            for (int k = 0; k < count; ++k) selMods.push_back(start + k);
        }
        const std::vector<int>& selLayers =
            (m_mode == EditorMode::Armor) ? m_armor.selectedLayers() : emptyLayers;
        ShipRenderer::draw(window, m_armorPreview, selLayers, selMods);
        // 画布叠加：网格、端点手柄、选中甲片、正在画的链 / 模块轮廓与吸附指示
        m_canvas.setSelectedModule(m_mode == EditorMode::Mount ? m_module.selectedModule() : -1);
        m_canvas.renderOverlay(window, m_previewArea, m_armor.activeLayer());
        window.setView(screenView);
        previewPxPerM = m_canvas.pxPerMeter();

        m_previewTag.setText("LIVE PREVIEW");
        const std::string name = (m_shipDoc.cfg.name && *m_shipDoc.cfg.name)
                                     ? std::string(m_shipDoc.cfg.name)
                                     : fileStem(m_currentPath);
        m_previewInfo.setText(name.empty() ? std::string("SHIP") : name);
    } else if (m_mode == EditorMode::Library) {
        m_previewTag.setText("MODULE PREVIEW");
        if (m_libLoaded && !m_libDoc.cfg.modules.empty() &&
            !m_modulePreview.GetPlates().empty()) {
            const ShipModule& sm = m_libDoc.cfg.modules.front();
            // 预览本体竖直（rotation = 0），所以炮口 = +x；挂架点/centered 走 ShipHardware 同一实现。
            ShipModule preview = sm;
            preview.geom.cx = 0.f;
            preview.geom.cy = 0.f;
            preview.geom.rotation_deg = 0.f;
            BarrelRenderInfo barrel;
            std::vector<BarrelRenderInfo> barrels;
            const bool hasBarrel =
                ShipHardware::BuildPreviewBarrel(preview, m_modulePreview, 0, barrel);
            if (hasBarrel) barrels.push_back(barrel);

            // 预览包围盒 = 本体 + 附带结构（不含炮管）；信息栏尺寸只显示本体。
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
            for (const auto& p : m_modulePreview.GetPlates()) {
                x0 = std::min({x0, p.localA.x, p.localB.x});
                y0 = std::min({y0, p.localA.y, p.localB.y});
                x1 = std::max({x1, p.localA.x, p.localB.x});
                y1 = std::max({y1, p.localA.y, p.localB.y});
                if (!p.attachment) {
                    bx0 = std::min({bx0, p.localA.x, p.localB.x});
                    by0 = std::min({by0, p.localA.y, p.localB.y});
                    bx1 = std::max({bx1, p.localA.x, p.localB.x});
                    by1 = std::max({by1, p.localA.y, p.localB.y});
                }
            }
            const float bodyW = (bx1 > bx0) ? (bx1 - bx0) : 0.f;
            const float bodyH = (by1 > by0) ? (by1 - by0) : 0.f;
            sf::FloatRect wb({x0, y0}, {std::max(x1 - x0, 1e-3f), std::max(y1 - y0, 1e-3f)});
            if (hasBarrel) {
                const float halfLen = barrel.length_m * 0.5f;
                const float bx0 = barrel.root.x - (barrel.centered ? halfLen : 0.f);
                const float bx1 = barrel.root.x + (barrel.centered ? halfLen : barrel.length_m);
                if (bx0 < wb.position.x) {
                    wb.size.x += wb.position.x - bx0;
                    wb.position.x = bx0;
                }
                wb.size.x = std::max(wb.size.x, bx1 - wb.position.x);
                wb.position.y = std::min(wb.position.y, barrel.root.y - barrel.halfWidth_m);
                wb.size.y = std::max(wb.size.y,
                                     (barrel.root.y + barrel.halfWidth_m) - wb.position.y);
            }

            const float pad = 1.55f;
            const float bw = std::max(wb.size.x, 1e-3f);
            const float bh = std::max(wb.size.y, 1e-3f);
            previewPxPerM = std::min(m_previewArea.size.x / (bw * pad),
                                     m_previewArea.size.y / (bh * pad));
            const sf::View pv = fitViewToBounds(wb, m_previewArea, vs, pad);
            window.setView(pv);

            // 世界网格（1/2/5 阶梯）在模块视图里画出比例感
            const float step = EditorTheme::niceMeters(previewPxPerM, 64.f);
            const sf::Vector2f vc = pv.getCenter();
            const sf::Vector2f vhs = pv.getSize() * 0.5f;
            const float gx0 = vc.x - vhs.x, gx1 = vc.x + vhs.x;
            const float gy0 = vc.y - vhs.y, gy1 = vc.y + vhs.y;
            sf::VertexArray grid(sf::PrimitiveType::Lines);
            int guard = 0;
            for (float x = std::ceil(gx0 / step) * step; x <= gx1 && guard < 200; x += step) {
                const bool axis = std::abs(x) < step * 0.01f;
                const sf::Color c = EditorTheme::paper(axis ? 34 : 8);
                grid.append(sf::Vertex{{x, gy0}, c});
                grid.append(sf::Vertex{{x, gy1}, c});
                ++guard;
            }
            guard = 0;
            for (float y = std::ceil(gy0 / step) * step; y <= gy1 && guard < 200; y += step) {
                const bool axis = std::abs(y) < step * 0.01f;
                const sf::Color c = EditorTheme::paper(axis ? 34 : 8);
                grid.append(sf::Vertex{{gx0, y}, c});
                grid.append(sf::Vertex{{gx1, y}, c});
                ++guard;
            }
            window.draw(grid);

            ShipRenderer::draw(window, m_modulePreview, {}, {}, barrels);
            window.setView(screenView);

            // 名称 / 角色 / 本体尺寸（炮管不计入尺寸）
            const std::string role = enumOptionName(
                ModField::Role, enumCurrentIndex(sm, ModField::Role, -1));
            char dims[64];
            std::snprintf(dims, sizeof(dims), "%.1f x %.1f m", bodyW, bodyH);
            m_previewInfo.setText(std::string(sm.geom.name ? sm.geom.name : "(unnamed)") +
                                  "  /  " + role + "  /  " + dims);
        } else {
            m_previewInfo.setText("NO DEFINITION OPEN");
            m_libHintText.setCentered({m_previewArea.position.x + m_previewArea.size.x * 0.5f,
                                       m_previewArea.position.y + m_previewArea.size.y * 0.5f});
            m_libHintText.draw(window);
        }
    }

    // 预览标签 / 对象信息 / 比例尺
    if (m_mode == EditorMode::Library ||
        (m_shipLoaded && m_mode != EditorMode::Library)) {
        m_previewTag.setPosition({m_previewArea.position.x + 22.f, 78.f});
        m_previewInfo.setPosition({m_previewArea.position.x + 22.f, 98.f});
        m_previewTag.draw(window);
        m_previewInfo.draw(window);

        if (previewPxPerM > 0.f) {
            const float meters = EditorTheme::niceMeters(previewPxPerM, 120.f);
            const float len = meters * previewPxPerM;
            const float bx = m_previewArea.position.x + 22.f;
            const float by = h - 38.f;
            EditorTheme::drawScaleBar(window, bx, by, len);
            m_scaleText.setText(EditorTheme::metersLabel(meters));
            m_scaleText.setLeftCentered({bx + len + 8.f, by});
            m_scaleText.draw(window);
        }
    }

    // 预览区左缘分隔线
    UiTheme::drawVLine(window, m_previewArea.position.x, 0.f, h,
                       EditorTheme::paper(34), 1.f);

    if (m_listVisible) {
        if (m_shipFiles.empty()) {
            m_hintText.setPosition(sf::Vector2f(m_listArea.position.x + 12.f,
                                                m_listArea.position.y + 8.f));
            m_hintText.draw(window);
        } else {
            for (size_t i = 0; i < m_fileRows.size(); ++i) {
                const float ry = m_listArea.position.y + 8.f + kRowH * static_cast<float>(i);
                if (static_cast<int>(i) == m_selectedFile) {
                    sf::RectangleShape hl({m_listArea.size.x, kRowH});
                    hl.setPosition({m_listArea.position.x + 2.f, ry - 4.f});
                    hl.setFillColor(EditorTheme::select(16));
                    window.draw(hl);
                    UiTheme::drawVLine(window, m_listArea.position.x + 6.f,
                                       ry - 1.f, ry + kRowH - 7.f,
                                       EditorTheme::select(230), 2.f);
                }
                auto& t = m_fileRows[i];
                t.setColor(static_cast<int>(i) == m_selectedFile
                               ? EditorTheme::select(250)
                               : EditorTheme::paper(150));
                t.setPosition(sf::Vector2f(m_listArea.position.x + 12.f, ry));
                t.draw(window);
            }
        }
    }

    if (!m_listVisible) {
        if (m_kind == EditorKind::Ship) {
            const bool armor = (m_mode == EditorMode::Armor);
            m_modeArmorBtn.setTextColors(armor ? EditorTheme::select(240) : EditorTheme::paper(150),
                                         Palette::DARK_BASE);
            m_modeMountBtn.setTextColors(armor ? EditorTheme::paper(150) : EditorTheme::select(240),
                                         Palette::DARK_BASE);
            m_modeArmorBtn.render(window);
            m_modeMountBtn.render(window);
            const Button& act = armor ? m_modeArmorBtn : m_modeMountBtn;
            const sf::Vector2f bp = act.getPosition();
            const sf::Vector2f bs = act.getSize();
            UiTheme::drawHLine(window, bp.x, bp.x + bs.x, bp.y + bs.y + 2.f,
                               EditorTheme::select(230), 2.f);
        }
        float sy = 0.f;   // 状态行 y：当前子编辑器内容底部（不越过 Back）
        if (m_mode == EditorMode::Armor) {
            if (m_shipLoaded) m_armor.render(window);
            sy = m_armor.statusY();
        } else {
            if (hasDoc()) m_module.render(window);
            sy = m_module.statusY();
        }
        m_statusText.setPosition({kPanelX + 4.f, sy});
        m_statusText.draw(window);
    }

    m_openButton.render(window);
    m_saveButton.render(window);
    m_saveAsButton.render(window);
    if (m_mode == EditorMode::Library) {
        m_newModButton.render(window);
        m_delModButton.render(window);
    }
    m_backButton.render(window);

    if (modalOpen()) {
        window.draw(m_promptPanel);
        if (m_modalKind == ModalKind::SaveAs) {
            m_promptLabel.draw(window);
            m_inputBox.render(window);
        } else {
            m_confirmText.draw(window);
        }
        m_okButton.render(window);
        m_cancelButton.render(window);
    }

    UiTheme::drawCornerMarksIn(window, {w, h}, 28.f, 22.f, EditorTheme::paper(36), 1.f);
    m_mouseCrosshair.drawAt(window, 1.f);  // 最后画，置顶
}


void EditorSession::layoutForWindow(const sf::RenderWindow& window) {
    sf::Vector2u sz = window.getSize();
    float w = static_cast<float>(sz.x);
    float h = static_cast<float>(sz.y);
    m_winSize = sf::Vector2f(w, h);

    m_titleText.setPosition(sf::Vector2f(50.f, 14.f));
    m_subtitleText.setPosition(sf::Vector2f(52.f, 64.f));

    m_openButton.setPosition(sf::Vector2f(w - 210.f, 20.f));
    m_saveButton.setPosition(sf::Vector2f(w - 380.f, 20.f));
    m_saveAsButton.setPosition(sf::Vector2f(w - 550.f, 20.f));
    m_newModButton.setPosition(sf::Vector2f(w - 720.f, 20.f));
    m_delModButton.setPosition(sf::Vector2f(w - 890.f, 20.f));

    m_backButton.setPosition(sf::Vector2f(50.f, h - 70.f));

    // 右侧预览区：从 kPreviewLeft 到窗口右缘
    m_previewArea = sf::FloatRect(sf::Vector2f(kPreviewLeft, 0.f),
                                  sf::Vector2f(std::max(w - kPreviewLeft, 10.f), h));

    m_modeArmorBtn.setPosition({kPanelX, kModeTop});
    m_modeMountBtn.setPosition({kPanelX + 126.f, kModeTop});

    const bool  wide = (m_modalKind == ModalKind::ConfirmDelete);
    const float pw = wide ? 680.f : 480.f, ph = 230.f;
    const float px = (w - pw) * 0.5f, py = (h - ph) * 0.5f;
    m_promptPanel.setSize(sf::Vector2f(pw, ph));
    m_promptPanel.setPosition(sf::Vector2f(px, py));
    m_promptLabel.setPosition(sf::Vector2f(px + 20.f, py + 20.f));
    // 输入框：水平居中于弹窗，垂直在原框区中线（size/center 中心定位）
    const float boxW = pw - 40.f, boxH = 44.f;
    m_inputBox.setSize(sf::Vector2f(boxW, boxH));
    m_inputBox.setCenter(sf::Vector2f(px + pw * 0.5f, py + 70.f + boxH * 0.5f));
    m_confirmText.setPosition(sf::Vector2f(px + 20.f, py + 78.f));
    m_okButton.setPosition(sf::Vector2f(px + 20.f, py + ph - 60.f));
    m_cancelButton.setPosition(sf::Vector2f(px + pw - 136.f, py + ph - 60.f));

    m_armor.layout(sf::Vector2f(w, h));
    m_module.layout(sf::Vector2f(w, h));
}
