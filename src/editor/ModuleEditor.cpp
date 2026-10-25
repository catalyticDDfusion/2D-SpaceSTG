#include "ModuleEditor.h"
#include "EditorLayout.h"
#include "../core/Utility.h"
#include "../shipyard/ModuleRegistry.h"
#include "../shipyard/ValueParse.h"
#include "../shipyard/MissileRegistry.h"
#include "../system/fluid/Tank.h"
#include <algorithm>

// ============================================================
// 模块编辑器布局常量（左面板 50..430；共享量在 EditorLayout.h）
// ============================================================
namespace {

constexpr float kModLabelW  = 112.f;              // 行标签宽
constexpr float kModWidgetX = kPanelX + kModLabelW + 6.f;   // 行控件左缘
constexpr float kModWidgetW = kPreviewLeft - kModWidgetX - 6.f;
constexpr float kModRowH    = 22.f;               // 行高（比护甲紧凑，Magazine 字段多）
constexpr float kModRowGap  = 2.f;
constexpr float kModNavTop  = 150.f;              // 模块导航按钮行 y
constexpr float kModRowTop  = 190.f;              // 字段行起始 y

}  // namespace

ModuleEditor::ModuleEditor()
{
    m_modTitle.setCharacterSize(18);
    m_modTitle.setColor(sf::Color(210, 225, 245, 255));

    auto makeNav = [this](const char* text, float w, sf::Color idle) {
        Button b;
        b.setText(text);
        b.setSize(sf::Vector2f(w, kBoxH));
        b.setColors(idle, sf::Color(idle.r + 25, idle.g + 25, idle.b + 25, idle.a),
                    sf::Color(idle.r - 12, idle.g - 12, idle.b - 12, 255));
        return b;
    };
    m_modPrevBtn = makeNav("<", 46.f, sf::Color(60, 80, 110, 220));
    m_modPrevBtn.setCallback([this]() {
        if (m_selModule > 0) { --m_selModule; m_modRebuildPending = true; }
    });
    m_modNextBtn = makeNav(">", 46.f, sf::Color(60, 80, 110, 220));
    m_modNextBtn.setCallback([this]() {
        const int n = m_doc ? static_cast<int>(m_doc->cfg.modules.size()) : 0;
        if (m_selModule + 1 < n) { ++m_selModule; m_modRebuildPending = true; }
    });
    m_modDelBtn = makeNav("Del", 84.f, sf::Color(90, 40, 40, 220));
    m_modDelBtn.setCallback([this]() { setModOp(ModOp::DelModule, -1); });
    m_modAddBtn = makeNav("+Module", 92.f, sf::Color(50, 80, 110, 220));
    m_modAddBtn.setCallback([this]() { setModOp(ModOp::AddModule, -1); });
}

void ModuleEditor::setStatus(std::function<void(const std::string&)> cb) {
    m_setStatus = std::move(cb);
}

void ModuleEditor::clear() {
    m_modRows.clear();
    m_openDropdown = -1;          // 行结构重建 → 关闭任何打开的下拉
    m_selModule = -1;
    m_modRebuildPending = false;
    m_modOp = ModOp::None;
    m_modOpExtra = -1;
}

// cfg → 重建当前模块全部行控件 + 布局。
// 只重建行控件，不置 needsPreview（模块结构变更不重建预览）。
// ★ 重建前暂存 m_selModule：导航(< / >)与结构操作(AddModule/DelModule)会在
//   回调里改 m_selModule 再置 m_modRebuildPending，若被 clear() 抹掉就会回跳
//   到第 1 个模块（左右按钮失灵）。外部要重置选中时先调用 clear()（选中=-1），
//   重建时自然回落到第 1 个模块。
void ModuleEditor::rebuild(ShipConfigIO::ShipDocument& doc, sf::Vector2f winSize) {
    const int keepSel = m_selModule;   // 保留当前选中（导航/结构操作后不回跳）
    clear();
    m_doc = &doc;
    m_winSize = winSize;
    m_selModule = keepSel;
    m_rowTop = showNav() ? kModRowTop : kModNavTop;   // 库模式无导航行 → 字段上移

    const auto& mods = m_doc->cfg.modules;
    if (mods.empty()) {
        m_selModule = -1;
        m_def = nullptr;
        m_modTitle.setText(m_editMode == ModEditMode::Mount ? "No mounts" : "No module loaded");
        layoutModEditor();
        return;
    }
    if (m_selModule < 0) m_selModule = 0;
    if (m_selModule >= static_cast<int>(mods.size()))
        m_selModule = static_cast<int>(mods.size()) - 1;
    ShipModule& M = m_doc->cfg.modules[m_selModule];
    syncDerivedModule(M);
    const int mi = m_selModule;
    const std::string roleName =
        enumOptionName(ModField::Role, enumCurrentIndex(M, ModField::Role, -1));

    if (m_editMode == ModEditMode::Mount) {
        m_def = ModuleRegistry::get(M.geom.id);
        m_modTitle.setText("Mount " + std::to_string(mi + 1) + "/" +
                             std::to_string(mods.size()) + "  " +
                             (M.geom.name ? M.geom.name : "(unknown)") + "  [" + roleName + "]");
        buildMountRows(M, mi);
    } else {
        m_def = nullptr;
        m_modTitle.setText(std::string("Def  ") + (M.geom.name ? M.geom.name : "(unnamed)") +
                             "  [" + roleName + "]");
        buildDefRows(M, mi);
    }
    layoutModEditor();
}

const std::vector<const char*>* ModuleEditor::magCand() const {
    return (m_editMode == ModEditMode::Mount && m_def && !m_def->magazine.candidates.empty())
               ? &m_def->magazine.candidates : nullptr;
}

void ModuleEditor::buildDefRows(ShipModule& M, int mi) {
    addModInput ("name",  mi, ModField::Name, -1);
    addModEnum ("role",  mi, ModField::Role, -1);
    addModEnum ("shape", mi, ModField::Shape, -1);
    if (M.role != ModuleRole::Tank) {          // 储罐长宽是实例参数
        addModInput("hw", mi, ModField::Hw, -1);
        if (M.role == ModuleRole::Engine)
            addModReadOnly("hh", "= hw (square)");   // 反应堆长=宽，只读
        else
            addModInput("hh", mi, ModField::Hh, -1);
    }
    addModInput("bottomHW", mi, ModField::BottomHW, -1);
    addModEnum ("material", mi, ModField::Material, -1);
    addModInput("thickness", mi, ModField::Thickness, -1);
    addModInput("color", mi, ModField::Color, -1);
    addModEnum ("type", mi, ModField::Type, -1);
    addModBool ("canCookoff", mi, ModField::CanCookoff, -1);

    switch (M.role) {
    case ModuleRole::Gun: {
        addModInput("cooldown",  mi, ModField::GunCooldown, -1);
        addModInput("rotSpeed",       mi, ModField::GunRotSpeed, -1);
        addModInput("barrelLength",   mi, ModField::GunBarrelLength, -1);
        addModInput("barrelRadius",   mi, ModField::GunBarrelRadius, -1);
        for (int s = 0; s < static_cast<int>(M.gun.slots.size()); ++s) {
            const std::string p = "s" + std::to_string(s);
            addModInput((p + " name").c_str(),    mi, ModField::GunSlotName, s);
            addModEnum ((p + " material").c_str(), mi, ModField::GunSlotMaterial, s);
            addModInput((p + " radius").c_str(),  mi, ModField::GunSlotRadius, s);
            addModInput((p + " length").c_str(),  mi, ModField::GunSlotLength, s);
            addModInput((p + " speed").c_str(),   mi, ModField::GunSlotSpeed, s);
            addModInput((p + " sprdPar").c_str(), mi, ModField::GunSlotSpreadPar, s);
            addModInput((p + " sprdPrp").c_str(), mi, ModField::GunSlotSpreadPerp, s);
            addModInput((p + " color").c_str(),   mi, ModField::GunSlotColor, s);
            addModInput((p + " perShot").c_str(), mi, ModField::GunSlotAmmoPerShot, s);
            addModInput((p + " tracer").c_str(),  mi, ModField::GunSlotTracerWidth, s);
            addModInput((p + " capacity").c_str(), mi, ModField::GunSlotCapacity, s);
            addModEnum ((p + " warhead").c_str(),  mi, ModField::GunSlotWarhead, s);
            addModOp((p + " —").c_str(), "-slot", ModOp::DelGunSlot, mi, s);
        }
        addModOp("slots —", "+slot", ModOp::AddGunSlot, mi, -1);
        break;
    }
    case ModuleRole::Launcher:
        addModInput("cooldown", mi, ModField::LauncherCooldown, -1);
        break;
    case ModuleRole::Magazine: {
        addModBool ("beamRiding", mi, ModField::MagCanBeamRiding, -1);
        for (int i = 0; i < static_cast<int>(M.magazine.candidates.size()); ++i) {
            const std::string p = "cand" + std::to_string(i);
            addModReadOnly(p.c_str(), M.magazine.candidates[static_cast<size_t>(i)]
                                          ? M.magazine.candidates[static_cast<size_t>(i)] : "");
            addModOp((p + " —").c_str(), "Del", ModOp::DelCandidate, mi, i);
        }
        addModEnum("candidates", mi, ModField::MagCandidateAdd, -1);
        break;
    }
    case ModuleRole::Ciws:
        addModInput("cooldown",    mi, ModField::CiwsCooldown, -1);
        addModInput("closingTime", mi, ModField::CiwsClosingTime, -1);
        addModInput("capacity",    mi, ModField::CiwsCapacity, -1);
        addModInput("ammoName",    mi, ModField::CiwsName, -1);
        addModEnum ("warhead",     mi, ModField::CiwsWarhead, -1);
        addModEnum ("material",    mi, ModField::CiwsMat, -1);
        addModInput("radius",      mi, ModField::CiwsRadius, -1);
        addModInput("length",      mi, ModField::CiwsLength, -1);
        addModInput("speed",       mi, ModField::CiwsSpeed, -1);
        addModInput("sprdPar",     mi, ModField::CiwsSpreadPar, -1);
        addModInput("sprdPrp",     mi, ModField::CiwsSpreadPerp, -1);
        addModInput("color",       mi, ModField::CiwsColor, -1);
        addModInput("perShot",     mi, ModField::CiwsPerShot, -1);
        addModInput("tracerWidth", mi, ModField::CiwsTracerWidth, -1);
        addModInput("rotSpeed",       mi, ModField::CiwsRotSpeed, -1);
        addModInput("barrelLength",   mi, ModField::CiwsBarrelLength, -1);
        addModInput("barrelRadius",   mi, ModField::CiwsBarrelRadius, -1);
        break;
    case ModuleRole::Tank:
        addModEnum ("fluid",     mi, ModField::TankFluid, -1);
        addModInput("priority",  mi, ModField::TankPriority, -1);
        addModInput("reserve",   mi, ModField::TankReserveFraction, -1);
        break;
    case ModuleRole::Engine:
        addModEnum ("engineType",    mi, ModField::EngineType, -1);
        addModInput("expansionRatio", mi, ModField::EngineExpansionRatio, -1);
        addModInput("maxThrust",     mi, ModField::EngineMaxThrust, -1);
        addModInput("exhaustVelocity", mi, ModField::EngineVe, -1);
        addModInput("gimbalRate",    mi, ModField::EngineGimbalRate, -1);
        addModInput("gimbalLimit",   mi, ModField::EngineGimbalLimit, -1);
        addModReadOnly("reactorVol",
                       ValueParse::formatFloat(ReactorVolumeM3(M.geom.hw)) + " m3");
        break;
    case ModuleRole::Rcs:
        addModInput("thrustPerNozzle", mi, ModField::RcsThrust, -1);
        addModInput("exhaustVelocity", mi, ModField::RcsVe, -1);
        addModEnum ("fluid",           mi, ModField::RcsFluid, -1);
        addModEnum ("nozzleCount",     mi, ModField::RcsNozzleCount, -1);
        break;
    case ModuleRole::RailLauncher:
        addModEnum ("missile",       mi, ModField::RailMissile, -1);
        addModInput("cooldown",      mi, ModField::RailCooldown, -1);
        addModInput("launchSpeed",   mi, ModField::RailLaunchSpeed, -1);
        addModInput("reloadTime",    mi, ModField::RailReloadTime, -1);
        addModInput("reloads",       mi, ModField::RailReloads, -1);
        addModInput("tubesAcross",   mi, ModField::RailTubesAcross, -1);
        addModInput("rows",          mi, ModField::RailRows, -1);
        addModInput("railLength",    mi, ModField::RailLength, -1);
        addModInput("railHalfWidth", mi, ModField::RailHalfWidth, -1);
        addModInput("rotSpeed",      mi, ModField::RailRotSpeed, -1);
        break;
    default:   // Hull / Nozzle：仅通用字段
        break;
    }
}

void ModuleEditor::buildMountRows(ShipModule& M, int mi) {
    const ShipModule* def = m_def;

    addModEnum ("module", mi, ModField::MountDef, -1);   // 挂载键（定义名）下拉
    addModInput("cx",       mi, ModField::Cx, -1);
    addModInput("cy",       mi, ModField::Cy, -1);
    addModInput("rotation", mi, ModField::Rotation, -1);

    switch (M.role) {
    case ModuleRole::Gun:
        addModInput("arcStart", mi, ModField::GunFiringArcStart, -1);
        addModInput("arcEnd",   mi, ModField::GunFiringArcEnd, -1);
        for (int s = 0; s < static_cast<int>(M.gun.slots.size()); ++s) {
            std::string lab = "s" + std::to_string(s) + " ammo";
            if (def && s < static_cast<int>(def->gun.slots.size()) &&
                def->gun.slots[static_cast<size_t>(s)].ammo.name)
                lab += std::string(" (") + def->gun.slots[static_cast<size_t>(s)].ammo.name + ")";
            addModInput(lab.c_str(), mi, ModField::GunSlotCapacity, s);
        }
        break;
    case ModuleRole::Ciws:
        addModInput("arcStart", mi, ModField::CiwsFiringArcStart, -1);
        addModInput("arcEnd",   mi, ModField::CiwsFiringArcEnd, -1);
        addModInput("ammo",     mi, ModField::CiwsCapacity, -1);
        break;
    case ModuleRole::RailLauncher:
        addModInput("arcStart", mi, ModField::RailFiringArcStart, -1);
        addModInput("arcEnd",   mi, ModField::RailFiringArcEnd, -1);
        break;
    case ModuleRole::Magazine:
        for (int s = 0; s < static_cast<int>(M.magazine.slots.size()); ++s) {
            const std::string p = "s" + std::to_string(s);
            addModEnum ((p + " missile").c_str(), mi, ModField::MagSlotMissile, s);
            addModInput((p + " count").c_str(),  mi, ModField::MagSlotCount, s);
            addModOp((p + " —").c_str(), "-slot", ModOp::DelMagSlot, mi, s);
        }
        addModOp("slots —", "+slot", ModOp::AddMagSlot, mi, -1);
        break;
    case ModuleRole::Tank: {
        addModInput("hw", mi, ModField::Hw, -1);
        addModInput("hh", mi, ModField::Hh, -1);
        addModInput("rack", mi, ModField::TankRack, -1);
        // 容量为推导量：只读（单罐几何容量 × 虚空容积系数）
        const int   n   = std::clamp(M.tank.rack, 1, kTankRackMax);
        const float fac = RackVoidFactor(n);
        std::string cap = ValueParse::formatFloat(
                              TankCapacityKg(M.geom.hw, M.geom.hh, M.tank.fluid) * fac) + " kg";
        if (n > 1)
            cap += "  (rack " + std::to_string(n) + ", void x"
                 + ValueParse::formatFloat(fac) + ")";
        addModReadOnly("capacity", cap);
        break;
    }
    default:   // Hull / Launcher / Engine / Nozzle：只有位置 + 朝向
        break;
    }
}

void ModuleEditor::applyMountDef(int mi, int idx) {
    ShipModule* M = modAt(*m_doc, mi);
    const auto& ids = ModuleRegistry::ids();
    if (!M || idx < 0 || idx >= static_cast<int>(ids.size())) return;

    ModuleMount mt;
    mt.defId        = ids[static_cast<size_t>(idx)];
    mt.cx           = M->geom.cx;
    mt.cy           = M->geom.cy;
    mt.rotation_deg = M->geom.rotation_deg;

    ShipModule nm;
    std::string err;
    if (!ModuleRegistry::resolveOne(nm, mt, &err)) {
        if (m_setStatus) m_setStatus(err);
        return;
    }
    *M = std::move(nm);
    if (m_setStatus) m_setStatus("");
}

void ModuleEditor::addModInput(const char* label, int mi, ModField f, int extra) {
    ModRow r;
    r.widget = ModWidget::Input;
    r.key = ModFieldKey{mi, f, extra};
    r.label.setText(label);
    r.label.setCharacterSize(15);
    r.label.setColor(sf::Color(130, 145, 170, 255));
    r.box.setBorderThickness(1.f);
    r.box.setBorderColor(sf::Color(100, 120, 150, 0));   // 透明：不画边框
    r.box.setFillColor(sf::Color(14, 18, 28, 0));        // 透明：不画填充
    r.box.setTextColor(sf::Color(225, 230, 240, 255));
    r.box.setText(modFieldString(*m_doc, mi, f, extra));
    r.box.setSize(sf::Vector2f(kModWidgetW, kModRowH));
    r.box.setOnConfirm([this, key = r.key]() { commitModField(key); });
    r.box.setOnBlur([this, key = r.key]() { commitModField(key); });
    m_modRows.push_back(std::move(r));
}

void ModuleEditor::addModEnum(const char* label, int mi, ModField f, int extra) {
    ModRow r;
    r.widget = ModWidget::EnumBtn;
    r.key = ModFieldKey{mi, f, extra};
    r.label.setText(label);
    r.label.setCharacterSize(15);
    r.label.setColor(sf::Color(130, 145, 170, 255));
    r.btn.setText(modFieldString(*m_doc, mi, f, extra));
    r.btn.setSize(sf::Vector2f(kModWidgetW, kModRowH));
    r.btn.setColors(sf::Color(60, 80, 110, 220), sf::Color(85, 115, 150, 240),
                    sf::Color(40, 54, 78, 255));
    const int rowIdx = static_cast<int>(m_modRows.size());   // 本行下标（打开下拉用）
    r.btn.setCallback([this, rowIdx]() { toggleDropdown(rowIdx); });
    m_modRows.push_back(std::move(r));
}

void ModuleEditor::addModBool(const char* label, int mi, ModField f, int extra) {
    ModRow r;
    r.widget = ModWidget::BoolBtn;
    r.key = ModFieldKey{mi, f, extra};
    r.label.setText(label);
    r.label.setCharacterSize(15);
    r.label.setColor(sf::Color(130, 145, 170, 255));
    r.btn.setText(modFieldString(*m_doc, mi, f, extra));
    r.btn.setSize(sf::Vector2f(kModWidgetW, kModRowH));
    r.btn.setColors(sf::Color(60, 80, 110, 220), sf::Color(85, 115, 150, 240),
                    sf::Color(40, 54, 78, 255));
    r.btn.setCallback([this, key = r.key]() { toggleModBool(key); });
    m_modRows.push_back(std::move(r));
}

void ModuleEditor::addModReadOnly(const char* label, const std::string& value) {
    ModRow r;
    r.widget = ModWidget::ReadOnly;
    r.label.setText(label);
    r.label.setCharacterSize(15);
    r.label.setColor(sf::Color(130, 145, 170, 255));
    r.value.setText(value);
    r.value.setCharacterSize(15);
    r.value.setColor(sf::Color(190, 210, 235, 255));
    m_modRows.push_back(std::move(r));
}

void ModuleEditor::addModOp(const char* label, const char* text, ModOp op, int mi, int extra) {
    ModRow r;
    r.widget = ModWidget::OpBtn;
    r.key = ModFieldKey{mi, ModField::Name, extra};
    r.label.setText(label);
    r.label.setCharacterSize(15);
    r.label.setColor(sf::Color(130, 145, 170, 255));
    r.btn.setText(text);
    r.btn.setSize(sf::Vector2f(kModWidgetW, kModRowH));
    const bool del = (op == ModOp::DelGunSlot || op == ModOp::DelMagSlot);
    r.btn.setColors(del ? sf::Color(90, 40, 40, 220)  : sf::Color(50, 80, 110, 220),
                    del ? sf::Color(140, 55, 55, 240) : sf::Color(70, 110, 150, 240),
                    del ? sf::Color(60, 26, 26, 255)  : sf::Color(34, 54, 78, 255));
    r.btn.setCallback([this, op, extra]() { setModOp(op, extra); });
    m_modRows.push_back(std::move(r));
}

ModRow* ModuleEditor::findModRow(int mi, ModField f, int extra) {
    for (auto& r : m_modRows)
        if (r.key.module == mi && r.key.field == f && r.key.extra == extra) return &r;
    return nullptr;
}

void ModuleEditor::commitModField(const ModFieldKey& key) {
    if (!m_doc) return;
    ModRow* row = findModRow(key.module, key.field, key.extra);
    if (!row) return;
    const std::string text = row->box.getText();

    std::string err;
    if (!applyModField(*m_doc, key.module, key.field, key.extra, text, err)) {
        if (m_setStatus) m_setStatus(err);
        row->box.setText(modFieldString(*m_doc, key.module, key.field, key.extra));
        return;
    }
    if (m_setStatus) m_setStatus("");
    row->box.setText(modFieldString(*m_doc, key.module, key.field, key.extra));

    // 反应堆 hw → 推导 hh/容积；储罐 hw/hh → 推导容量；rack → 推导虚空容积系数
    //（以上都要重建刷新只读行）；name → 标题栏显示显示名，也要重建才刷新
    const ShipModule* M = modAt(*m_doc, key.module);
    const bool rackChanged =
        M && M->role == ModuleRole::Tank && key.field == ModField::TankRack;
    const bool derivedChanged =
        key.field == ModField::Name || rackChanged ||
        (M && M->role == ModuleRole::Engine && key.field == ModField::Hw) ||
        (M && M->role == ModuleRole::Tank &&
         (key.field == ModField::Hw || key.field == ModField::Hh));
    if (derivedChanged) m_modRebuildPending = true;
    else                m_needsPreview = true;
    if (rackChanged)    m_needsPreview = true;
}

void ModuleEditor::toggleDropdown(int rowIdx) {
    if (m_openDropdown == rowIdx) { m_openDropdown = -1; return; }
    if (rowIdx >= 0 && rowIdx < static_cast<int>(m_modRows.size()))
        m_openDropdown = rowIdx;
}

sf::FloatRect ModuleEditor::dropdownRect(int rowIdx) const {
    const float rowY = m_rowTop + rowIdx * (kModRowH + kModRowGap);
    const int n = (rowIdx >= 0 && rowIdx < static_cast<int>(m_modRows.size()))
                      ? enumOptionCount(m_modRows[rowIdx].key.field, magCand()) : 0;
    float top = rowY + kModRowH;
    const float h = static_cast<float>(n) * kModRowH;
    if (m_winSize.y > 100.f && top + h > m_winSize.y - 8.f)
        top = std::max(8.f, m_winSize.y - 8.f - h);
    return sf::FloatRect(sf::Vector2f(kModWidgetX, top),
                         sf::Vector2f(kModWidgetW, h));
}

bool ModuleEditor::handleDropdownEvent(const sf::Event& event) {
    if (m_openDropdown < 0 || m_openDropdown >= static_cast<int>(m_modRows.size())) {
        m_openDropdown = -1;
        return false;
    }
    if (const auto* kp = event.getIf<sf::Event::KeyPressed>()) {
        if (kp->code == sf::Keyboard::Key::Escape) m_openDropdown = -1;
        return true;                        // 菜单打开时吞掉所有键盘输入
    }
    if (event.is<sf::Event::MouseWheelScrolled>()) return true;  // 吞掉滚轮（防缩放）
    if (event.is<sf::Event::MouseMoved>()) return false;         // 悬停高亮照常
    const auto* mb = event.getIf<sf::Event::MouseButtonPressed>();
    if (!mb || mb->button != sf::Mouse::Button::Left) return true;

    const int rowIdx = m_openDropdown;
    const ModFieldKey& key = m_modRows[rowIdx].key;
    sf::FloatRect menu = dropdownRect(rowIdx);
    const sf::Vector2f p(static_cast<float>(mb->position.x), static_cast<float>(mb->position.y));
    if (!menu.contains(p)) { m_openDropdown = -1; return true; }   // 点菜单外 → 关闭

    int item = static_cast<int>((p.y - menu.position.y) / kModRowH);
    if (item < 0 || item >= enumOptionCount(key.field, magCand())) { m_openDropdown = -1; return true; }

    ShipModule* M = modAt(*m_doc, key.module);
    if (!M) { m_openDropdown = -1; return true; }
    m_openDropdown = -1;

    if (key.field == ModField::MountDef) {
        applyMountDef(key.module, item);
        m_modRebuildPending = true;
        m_needsPreview = true;
        return true;
    }

    const bool structural = enumApplyIndex(*M, key.field, key.extra, item, magCand());
    syncDerivedModule(*M);
    if (structural) {
        m_modRebuildPending = true;          // 行结构变化 → 事件尾部整组重建
    } else {
        if (ModRow* r = findModRow(key.module, key.field, key.extra))
            r->btn.setText(modFieldString(*m_doc, key.module, key.field, key.extra));
        m_needsPreview = true;
    }
    return true;
}

void ModuleEditor::drawDropdown(sf::RenderWindow& window) {
    if (m_openDropdown < 0 || m_openDropdown >= static_cast<int>(m_modRows.size())) return;
    const ModRow& row = m_modRows[m_openDropdown];
    const ShipModule* M = modAt(*m_doc, row.key.module);
    if (!M) return;

    const sf::FloatRect menu = dropdownRect(m_openDropdown);
    sf::RectangleShape panel(menu.size);
    panel.setPosition(menu.position);
    panel.setFillColor(sf::Color(24, 30, 42, 250));
    panel.setOutlineColor(sf::Color(110, 130, 160, 220));
    panel.setOutlineThickness(1.f);
    window.draw(panel);

    const int cur = enumCurrentIndex(*M, row.key.field, row.key.extra, magCand());
    const int n = enumOptionCount(row.key.field, magCand());
    for (int i = 0; i < n; ++i) {
        if (i == cur) {                      // 当前值 → 高亮条
            sf::RectangleShape hl(sf::Vector2f(kModWidgetW, kModRowH));
            hl.setPosition({menu.position.x, menu.position.y + i * kModRowH});
            hl.setFillColor(sf::Color(70, 100, 140, 200));
            window.draw(hl);
        }
        TextRender t;
        t.setText(enumOptionName(row.key.field, i, magCand()));
        t.setCharacterSize(15);
        t.setColor(i == cur ? sf::Color(255, 205, 85, 255) : sf::Color(205, 215, 235, 255));
        t.setPosition({menu.position.x + 8.f, menu.position.y + i * kModRowH + 3.f});
        t.draw(window);
    }
}

void ModuleEditor::toggleModBool(const ModFieldKey& key) {
    if (!m_doc) return;
    ShipModule* M = modAt(*m_doc, key.module);
    if (!M) return;
    switch (key.field) {
    case ModField::CanCookoff:      M->canCookoff = !M->canCookoff; break;
    case ModField::MagCanBeamRiding: M->magazine.canBeamRiding = !M->magazine.canBeamRiding; break;
    default: return;
    }
    if (ModRow* r = findModRow(key.module, key.field, key.extra))
        r->btn.setText(modFieldString(*m_doc, key.module, key.field, key.extra));
    m_needsPreview = true;
}

void ModuleEditor::setModOp(ModOp op, int extra) {
    m_modOp = op;
    m_modOpExtra = extra;
}

// 结构变更统一在此执行（handleEvent 尾部调用，防按钮回调里 erase 迭代器失效）
void ModuleEditor::applyModOps() {
    if (m_modOp == ModOp::None) return;
    const ModOp op = m_modOp;
    const int extra = m_modOpExtra;
    m_modOp = ModOp::None;
    m_modOpExtra = -1;
    if (!m_doc) return;

    auto& mods = m_doc->cfg.modules;
    switch (op) {
    case ModOp::AddModule: {
        if (m_editMode == ModEditMode::Mount) {
            const auto& ids = ModuleRegistry::ids();
            if (ids.empty()) {
                if (m_setStatus) m_setStatus("no module definitions in data/modules/");
                break;
            }
            ModuleMount mt;
            mt.defId = ids.front();
            ShipModule m;
            std::string err;
            if (!ModuleRegistry::resolveOne(m, mt, &err)) {
                if (m_setStatus) m_setStatus(err);
                break;
            }
            mods.push_back(std::move(m));
            m_selModule = static_cast<int>(mods.size()) - 1;
            m_modRebuildPending = true;
            break;
        }
        ShipModule m;
        m.geom.name = dupString(*m_doc, "NewModule");
        m.geom.shape = ModuleShape::Rect;
        m.geom.cx = 0.f; m.geom.cy = 0.f;
        m.geom.hw = 4.f; m.geom.hh = 4.f;
        m.geom.bottomHW = 0.f;
        m.geom.material = &Materials::STEEL;
        m.geom.thickness = 0.05f;
        m.geom.color = sf::Color(200, 200, 200);
        m.geom.type = ModuleType::Structure;
        m.role = ModuleRole::Hull;
        mods.push_back(std::move(m));
        m_selModule = static_cast<int>(mods.size()) - 1;
        m_modRebuildPending = true;
        break;
    }
    case ModOp::DelModule:
        if (m_selModule >= 0 && m_selModule < static_cast<int>(mods.size())) {
            mods.erase(mods.begin() + m_selModule);
            if (mods.empty()) m_selModule = -1;
            else if (m_selModule >= static_cast<int>(mods.size()))
                m_selModule = static_cast<int>(mods.size()) - 1;
            m_modRebuildPending = true;
        }
        break;
    case ModOp::AddGunSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M) { M->gun.slots.push_back(AmmoSlot{}); m_modRebuildPending = true; }
        break;
    }
    case ModOp::DelGunSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M && extra >= 0 && extra < static_cast<int>(M->gun.slots.size())) {
            M->gun.slots.erase(M->gun.slots.begin() + extra);
            m_modRebuildPending = true;
        }
        break;
    }
    case ModOp::AddMagSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (!M) break;
        MagazineDef::Slot s;
        // 挂载模式：默认取定义候选清单首项（保证落在候选内）
        const char* id = nullptr;
        if (const std::vector<const char*>* cand = magCand()) id = cand->front();
        else if (!MissileRegistry::ids().empty()) id = MissileRegistry::ids().front().c_str();
        if (const MissileAmmoType* def = id ? MissileRegistry::get(id) : nullptr) {
            s.missileId = def->id;
            s.ammo      = *def;
        }
        s.count = 1;
        M->magazine.slots.push_back(std::move(s));
        m_modRebuildPending = true;
        break;
    }
    case ModOp::DelMagSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M && extra >= 0 && extra < static_cast<int>(M->magazine.slots.size())) {
            M->magazine.slots.erase(M->magazine.slots.begin() + extra);
            m_modRebuildPending = true;
        }
        break;
    }
    case ModOp::DelCandidate: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M && extra >= 0 && extra < static_cast<int>(M->magazine.candidates.size())) {
            M->magazine.candidates.erase(M->magazine.candidates.begin() + extra);
            m_modRebuildPending = true;
        }
        break;
    }
    default: break;
    }
}

void ModuleEditor::layoutModEditor() {
    m_modTitle.setPosition(sf::Vector2f(kPanelX, kModNavTop - 32.f));
    if (showNav()) {
        m_modPrevBtn.setPosition({kPanelX, kModNavTop});
        m_modNextBtn.setPosition({kPanelX + 52.f, kModNavTop});
        m_modDelBtn.setPosition({kPanelX + 104.f, kModNavTop});
        m_modAddBtn.setPosition({kPanelX + 194.f, kModNavTop});
    }

    float y = m_rowTop;
    for (auto& r : m_modRows) {
        r.label.setPosition({kPanelX, y + 3.f});
        switch (r.widget) {
        case ModWidget::Input: {
            r.box.setSize(sf::Vector2f(kModWidgetW, kModRowH));
            r.box.setCenter({kModWidgetX + kModWidgetW * 0.5f, y + kModRowH * 0.5f});
            break;
        }
        case ModWidget::EnumBtn:
        case ModWidget::BoolBtn:
        case ModWidget::OpBtn:
            r.btn.setSize(sf::Vector2f(kModWidgetW, kModRowH));
            r.btn.setPosition({kModWidgetX, y});
            break;
        case ModWidget::ReadOnly:
            r.value.setPosition({kModWidgetX, y + 3.f});
            break;
        }
        y += kModRowH + kModRowGap;
    }
    if (m_winSize.y > 100.f) {
        const float maxY = m_winSize.y - 96.f;
        if (y > maxY) y = maxY;
    }
    m_statusY = y;
}

void ModuleEditor::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    if (!m_doc) return;

    // 下拉菜单打开 → 模态优先：菜单可能覆盖下方行控件，防误触发
    bool consumed = false;
    if (m_openDropdown >= 0) consumed = handleDropdownEvent(event);
    if (!consumed) {
        if (showNav()) {
            m_modPrevBtn.handleEvent(event, window);
            m_modNextBtn.handleEvent(event, window);
            m_modDelBtn.handleEvent(event, window);
            m_modAddBtn.handleEvent(event, window);
        }
        for (auto& r : m_modRows)
            if (r.widget == ModWidget::EnumBtn || r.widget == ModWidget::BoolBtn ||
                r.widget == ModWidget::OpBtn)
                r.btn.handleEvent(event, window);
        for (auto& r : m_modRows)
            if (r.widget == ModWidget::Input)
                r.box.handleEvent(event, window);
    }
    applyModOps();
    if (m_modRebuildPending) { m_modRebuildPending = false; rebuild(*m_doc, m_winSize); }
}

bool ModuleEditor::consumeNeedsPreview() {
    const bool d = m_needsPreview;
    m_needsPreview = false;
    return d;
}

void ModuleEditor::render(sf::RenderWindow& window) {
    m_modTitle.draw(window);
    if (showNav()) {
        m_modPrevBtn.render(window);
        m_modNextBtn.render(window);
        m_modDelBtn.render(window);
        m_modAddBtn.render(window);
    }
    for (auto& r : m_modRows) {
        r.label.draw(window);
        switch (r.widget) {
        case ModWidget::Input:    r.box.render(window); break;
        case ModWidget::EnumBtn:
        case ModWidget::BoolBtn:
        case ModWidget::OpBtn:    r.btn.render(window); break;
        case ModWidget::ReadOnly: r.value.draw(window); break;
        }
    }
    drawDropdown(window);   // 下拉菜单置顶绘制
}

void ModuleEditor::layout(sf::Vector2f winSize) {
    m_winSize = winSize;
    layoutModEditor();
}
