#include "EditorSession.h"
#include "../core/Utility.h"
#include "../editor/ModFields.h"
#include "../shipyard/ModuleDefIO.h"
#include "../shipyard/ModuleRegistry.h"
#include "../shipyard/ShipHardware.h"
#include "../shipyard/ValueParse.h"
#include "../world/ShipRenderer.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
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
    m_titleText.setText("Ship Editor");
    m_titleText.setCharacterSize(48);
    m_hintText.setText("No files in the selected directory");
    m_hintText.setCharacterSize(24);
    m_statusText.setCharacterSize(16);
    m_libHintText.setText("Module Library — Open a definition in data/modules/");
    m_libHintText.setCharacterSize(24);
    m_promptLabel.setText("Save As — file name:");
    m_promptLabel.setCharacterSize(22);
    m_confirmText.setCharacterSize(18);

    m_titleText.setColor(sf::Color::White);
    m_hintText.setColor(sf::Color(160, 170, 190, 255));
    m_libHintText.setColor(sf::Color(150, 165, 190, 255));
    m_promptLabel.setColor(sf::Color(200, 210, 230, 255));
    m_confirmText.setColor(sf::Color(240, 215, 205, 255));

    // 状态（校验错误）
    m_statusText.setColor(sf::Color(255, 120, 120, 255));

    // ── 子编辑器错误提示 → 共享状态行 ──
    m_armor.setStatus([this](const std::string& s) { m_statusText.setText(s); });
    m_module.setStatus([this](const std::string& s) { m_statusText.setText(s); });

    // ── 模式切换按钮（舰船编辑器：护甲 / 挂载）──
    auto setupModeBtn = [](Button& b, const char* text) {
        b.setText(text);
        b.setSize(sf::Vector2f(120.f, 34.f));
        b.setColors(sf::Color(40, 70, 110, 220), sf::Color(55, 95, 150, 240),
                    sf::Color(28, 48, 80, 255));
    };
    setupModeBtn(m_modeArmorBtn, "Armor");
    m_modeArmorBtn.setCallback([this]() { switchMode(EditorMode::Armor); });
    setupModeBtn(m_modeMountBtn, "Mounts");
    m_modeMountBtn.setCallback([this]() { switchMode(EditorMode::Mount); });

    m_backButton.setText("Back");
    m_backButton.setSize(sf::Vector2f(160.f, 50.f));
    m_backButton.setCallback([this]() { if (m_onBack) m_onBack(); });

    // 右上角三个按钮：Save As / Save / Open
    m_openButton = makeNavButton("Open", [this]() { openFileList(); });
    m_saveButton = makeNavButton("Save", [this]() {
        if (!hasDoc()) return;
        if (m_mode == EditorMode::Library) {
            // 保存目标按显示名推导 → 改了 name 就在此把文件挪到新名字（引用键 id 不变）
            if (m_libDoc.cfg.modules.empty()) return;
            const char* nm = m_libDoc.cfg.modules.front().geom.name;
            saveCurrent(uniqueModulePath(nm ? nm : "", m_libPath));
            return;
        }
        if (m_currentPath.empty()) { beginSaveAs(); return; }
        saveCurrent(m_currentPath);
    });
    m_saveAsButton = makeNavButton("Save As", [this]() {
        if (hasDoc()) beginSaveAs();
    });

    // 模块库专属：新建定义文件 / 删除当前定义文件（仅 Library 模式绘制与响应）
    m_newModButton = makeNavButton("New", [this]() { newModule(); });
    m_delModButton = makeNavButton("Del", [this]() { beginDeleteModule(); });
    m_delModButton.setColors(sf::Color(90, 40, 40, 220), sf::Color(140, 55, 55, 240),
                             sf::Color(60, 26, 26, 255));

    // Save As 弹窗：OK / Cancel
    m_okButton.setText("OK");
    m_okButton.setSize(sf::Vector2f(130.f, 44.f));
    m_okButton.setColors(
        sf::Color(40, 90, 60, 240),
        sf::Color(55, 120, 80, 255),
        sf::Color(24, 56, 38, 255));
    m_okButton.setCallback([this]() {
        if (m_modalKind == ModalKind::ConfirmDelete) confirmDeleteModule();
        else                                         confirmSaveAs();
    });

    m_cancelButton.setText("Cancel");
    m_cancelButton.setSize(sf::Vector2f(130.f, 44.f));
    m_cancelButton.setColors(
        sf::Color(70, 70, 90, 240),
        sf::Color(95, 95, 120, 255),
        sf::Color(46, 46, 62, 255));
    m_cancelButton.setCallback([this]() { m_modalKind = ModalKind::None; });

    m_promptPanel.setFillColor(sf::Color(30, 36, 50, 245));

    // Save As 输入框：通用 TextInput 组件（样式与原手写框一致），Enter 提交
    m_inputBox.setSize(sf::Vector2f(420.f, 42.f));  // 实际尺寸在 layoutForWindow 覆盖
    m_inputBox.setBorderThickness(2.f);
    m_inputBox.setBorderColor(sf::Color(120, 140, 170, 220));
    m_inputBox.setFillColor(sf::Color(12, 16, 24, 255));
    m_inputBox.setTextColor(sf::Color(230, 235, 245, 255));
    m_inputBox.setOnConfirm([this]() {
        if (m_modalKind == ModalKind::SaveAs) confirmSaveAs();
    });

    m_background.setFillColor(sf::Color(16, 20, 28, 255));  // 深蓝灰，区分设置页
}

// ============================================================
// 文件列表
// ============================================================

void EditorSession::openFileList() {
    m_listMode = m_mode;
    const bool lib = (m_listMode == EditorMode::Library);

    // ★ 重新打开文件列表 → 清空当前工作区（预览内容、选中态、文档数据、保存目标）
    m_selectedFile = -1;
    m_module.clear();                      // 清掉模块编辑器（含选中模块/待执行操作）
    if (lib) {
        m_libLoaded = false;
        m_libDoc = ShipConfigIO::ShipDocument{};   // 连字符串池一起归零
        m_libPath.clear();
    } else {
        m_shipLoaded = false;
        m_shipDoc = ShipConfigIO::ShipDocument{};  // 连字符串池一起归零，不留旧数据
        m_currentPath.clear();
        m_armorPreview.ClearGeometry();        // 彻底清几何，不留上一艘船
        m_armor.clear();                       // 清掉护甲编辑器的行控件
    }

    m_shipFiles = lib ? ModuleDefIO::scan(kModuleDir) : ShipFileIO::scanShips(kShipDir);

    // 重建文本行。模块库显示定义里的显示名（name），改了名列表立刻跟着变；
    // 解析失败 / 名为空 → 回落文件名（= id）。舰船列表仍显示文件名。
    m_fileRows.clear();
    for (const auto& f : m_shipFiles) {
        std::string label = f;
        if (lib) {
            std::string nm = ModuleDefIO::readName(std::string(kModuleDir) + "/" + f);
            if (!nm.empty()) label = nm;
        }
        TextRender row;
        row.setText(label);
        row.setCharacterSize(24);
        m_fileRows.push_back(std::move(row));
    }

    // 列表点击区域：左栏标题下方，高 = 行数 × 行高
    m_listArea = sf::FloatRect(sf::Vector2f(50.f, 100.f),
                               sf::Vector2f(340.f, kRowH * static_cast<float>(m_shipFiles.size())));
    m_listVisible = true;
}

void EditorSession::loadFromList(size_t idx) {
    if (idx >= m_shipFiles.size()) return;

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
        // ★ 补齐 id/name：旧文件没有 id → 回落文件名主干。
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
        m_module.setMode(ModEditMode::Def);
        m_module.rebuild(m_libDoc, m_winSize);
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
    m_zoom         = 1.f;  // 新舰船重置缩放（与游戏初始一致）
    m_armor.clearSelection();  // 新舰船清空高亮（rebuild 会保留旧选中）

    m_armor.rebuild(m_shipDoc, m_winSize);    // 护甲编辑器：按 cfg 重建全部行控件 + 布局
    m_module.setMode(ModEditMode::Mount);
    m_module.rebuild(m_shipDoc, m_winSize);   // 挂载编辑器：选中首个挂载
    rebuildPreview();                         // 新舰船 → 预览装甲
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
    // 模态弹窗（Save As 输入 / 删除确认）：活动时吞掉其余所有事件
    if (modalOpen()) {
        m_okButton.handleEvent(event, window);
        m_cancelButton.handleEvent(event, window);
        if (m_modalKind == ModalKind::SaveAs) m_inputBox.handleEvent(event, window);
        // Esc 关闭整个弹窗（输入框自身的 Esc 只负责失焦）
        if (const auto* kp = event.getIf<sf::Event::KeyPressed>())
            if (kp->code == sf::Keyboard::Key::Escape)
                m_modalKind = ModalKind::None;
        return;
    }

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
            if (idx >= 0) loadFromList(static_cast<size_t>(idx));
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
        // 文件路径由显示名决定 → 显示名变了就把旧文件挪走（= 重命名，引用键 id 不变）
        if (!m_libPath.empty() && m_libPath != path) {
            std::error_code ec;
            std::filesystem::remove(m_libPath, ec);
        }
        m_libPath = path;
        ModuleRegistry::reload();   // 定义变了 → 挂载解析取到新值
        return;
    }

    // 保存前同步推导量（储罐容量 / 反应堆容积 / 反应堆 hh=hw），保证 txt 与几何一致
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
        // 模块库兜底：name 为空 → 取当前文件名主干
        if (m_mode == EditorMode::Library && base.size() > 4 &&
            base.compare(base.size() - 4, 4, ".txt") == 0)
            base.erase(base.size() - 4);
    }
    m_inputBox.setText(base);
    m_inputBox.setFocused(true);  // 打开弹窗即聚焦，可直接输入
    m_okButton.setText("OK");     // beginDeleteModule 会把它改成 "Delete"，这里复位
    m_modalKind = ModalKind::SaveAs;
}

void EditorSession::confirmSaveAs() {
    std::string name;
    if (!ShipFileIO::normalizeSaveName(m_inputBox.getText(), name)) {
        std::cerr << "[Editor] invalid file name: '" << m_inputBox.getText() << "'\n";
        return;  // 保持弹窗打开，让用户改正
    }
    if (m_mode == EditorMode::Library) {
        // 弹窗输入的是【显示名】：id（引用键）不变 → 引用不断；只把文件挪到按显示名算出的新路径。
        if (!m_libDoc.cfg.modules.empty()) {
            m_libDoc.cfg.modules.front().geom.name = dupString(m_libDoc, name);
            saveCurrent(uniqueModulePath(name, m_libPath));
        }
    } else {
        saveCurrent(std::string(kShipDir) + "/" + name + ".txt");
    }
    m_modalKind = ModalKind::None;  // 保存完成（含失败）都关弹窗
}

// ============================================================
// 模块库：新建 / 删除定义文件
// ============================================================

// 全部舰船文件引用到的模块 id（文本扫描，见 mountRefsIn）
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

    // 占用 = 现存定义的 id ∪ 仍被任何舰船引用的 id。
    // 后半条兜住"删光整个 slug 家族后 anew 会捡回旧 id"的路径。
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
    m_okButton.setText("Delete");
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

// ============================================================
// 预览 / 模式
// ============================================================

void EditorSession::rebuildPreview() {
    if (!m_shipLoaded || m_mode == EditorMode::Library) return;   // 模块库无舰船几何
    m_armorPreview.ClearGeometry();
    // 预览与运行时同规格（全船统一 1m 段 / 0.01m 块）——形状/甲片数与实船逐位一致。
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
    m_kind = k;
    m_titleText.setText(k == EditorKind::Module ? "Module Editor" : "Ship Editor");
    // 种类决定唯一模式：舰船 = 护甲（可切挂载）；模块 = 模块库（无页签）
    m_mode = (k == EditorKind::Module) ? EditorMode::Library : EditorMode::Armor;
    m_statusText.setText("");
    m_module.clear();
    rebuildActiveEditor();
}

void EditorSession::switchMode(EditorMode mode) {
    if (m_mode == mode) return;
    // 页签只在舰船编辑器内切换；模块库模式由 setKind 设定
    if (m_kind != EditorKind::Ship || mode == EditorMode::Library) return;
    m_mode = mode;
    m_statusText.setText("");
    m_module.clear();            // 换文档 → 清掉绑定旧文档的行控件
    rebuildActiveEditor();
    if (m_shipLoaded && mode != EditorMode::Library) rebuildPreview();
}

// ============================================================
// 渲染
// ============================================================

void EditorSession::render(sf::RenderWindow& window) {
    sf::Vector2u vs = window.getSize();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                          {static_cast<float>(vs.x), static_cast<float>(vs.y)})));
    window.draw(m_background);
    m_titleText.draw(window);

    // ── 右侧舰船预览区 ──
    if (m_shipLoaded && m_mode != EditorMode::Library) {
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
            m_hintText.draw(window);
        } else {
            for (size_t i = 0; i < m_fileRows.size(); ++i) {
                auto& t = m_fileRows[i];
                t.setColor(static_cast<int>(i) == m_selectedFile
                               ? sf::Color(255, 200, 80, 255)
                               : sf::Color(200, 210, 230, 255));
                t.setPosition(sf::Vector2f(m_listArea.position.x + 12.f,
                                           m_listArea.position.y + 8.f
                                               + kRowH * static_cast<float>(i)));
                t.draw(window);
            }
        }
    }

    // ── 左面板编辑器（非列表态）──
    if (!m_listVisible) {
        if (m_kind == EditorKind::Ship) {
            m_modeArmorBtn.render(window);
            m_modeMountBtn.render(window);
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

        // 模块库模式：右侧预览区无舰船可画 → 提示文案
        if (m_mode == EditorMode::Library) {
            m_libHintText.setPosition({m_previewArea.position.x + 24.f,
                                       m_previewArea.position.y + 24.f});
            m_libHintText.draw(window);
        }
    }

    m_openButton.render(window);
    m_saveButton.render(window);
    m_saveAsButton.render(window);
    if (m_mode == EditorMode::Library) {
        m_newModButton.render(window);
        m_delModButton.render(window);
    }
    m_backButton.render(window);

    // ── 模态弹窗（Save As 输入 / 删除确认）──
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

    // 右上角按钮自右向左排（New/Del 仅模块库绘制，但一并占位以免切模式时跳位）
    m_openButton.setPosition(sf::Vector2f(w - 210.f, 24.f));
    m_saveButton.setPosition(sf::Vector2f(w - 380.f, 24.f));
    m_saveAsButton.setPosition(sf::Vector2f(w - 550.f, 24.f));
    m_newModButton.setPosition(sf::Vector2f(w - 720.f, 24.f));
    m_delModButton.setPosition(sf::Vector2f(w - 890.f, 24.f));

    // 返回按钮：左下
    m_backButton.setPosition(sf::Vector2f(50.f, h - 80.f));

    // 右侧预览区：从 kPreviewLeft 到窗口右缘
    m_previewArea = sf::FloatRect(sf::Vector2f(kPreviewLeft, 0.f),
                                  sf::Vector2f(std::max(w - kPreviewLeft, 10.f), h));

    // ── 模式切换按钮（左面板顶部，舰船编辑器两个页签）──
    m_modeArmorBtn.setPosition({kPanelX, kModeTop});
    m_modeMountBtn.setPosition({kPanelX + 126.f, kModeTop});

    // ── 模态弹窗：居中（删除确认文案长 → 面板加宽）──
    const bool  wide = (m_modalKind == ModalKind::ConfirmDelete);
    const float pw = wide ? 660.f : 460.f, ph = 210.f;
    const float px = (w - pw) * 0.5f, py = (h - ph) * 0.5f;
    m_promptPanel.setSize(sf::Vector2f(pw, ph));
    m_promptPanel.setPosition(sf::Vector2f(px, py));
    m_promptLabel.setPosition(sf::Vector2f(px + 20.f, py + 22.f));
    // 输入框：水平居中于弹窗，垂直在原框区中线（size/center 中心定位）
    const float boxW = pw - 40.f, boxH = 42.f;
    m_inputBox.setSize(sf::Vector2f(boxW, boxH));
    m_inputBox.setCenter(sf::Vector2f(px + pw * 0.5f, py + 68.f + boxH * 0.5f));
    m_confirmText.setPosition(sf::Vector2f(px + 20.f, py + 76.f));
    m_okButton.setPosition(sf::Vector2f(px + 20.f, py + ph - 66.f));
    m_cancelButton.setPosition(sf::Vector2f(px + pw - 150.f, py + ph - 66.f));

    // ── 左面板子编辑器重排（resize 后行控件跟随窗口，未加载时为空操作）──
    m_armor.layout(sf::Vector2f(w, h));
    m_module.layout(sf::Vector2f(w, h));
}
