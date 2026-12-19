#include "ModuleEditor.h"
#include "EditorLayout.h"
#include "core/audio/UiSound.h"
#include "../ui/UiTheme.h"
#include "../shipyard/ModuleRegistry.h"
#include "../shipyard/ValueParse.h"
#include "../shipyard/MissileRegistry.h"
#include "../shipyard/VlsLayout.h"
#include "../system/fluid/Tank.h"
#include <algorithm>

// ============================================================
// 模块编辑器布局常量（左面板 50..430；共享量在 EditorLayout.h）
// ============================================================
namespace {

constexpr float kModLabelW  = 130.f;              // 行标签宽
constexpr float kModWidgetX = kPanelX + kModLabelW + 6.f;   // 行控件左缘
constexpr float kModWidgetW = kPreviewLeft - kModWidgetX - 14.f;  // 右侧留滚动条
constexpr float kModRowH    = 28.f;               // 行高（比护甲紧凑，Magazine 字段多）
constexpr float kModRowGap  = 3.f;
constexpr float kModNavTop  = 168.f;              // 删除/新增按钮行 y
constexpr float kModRowTop  = 208.f;              // 可滚动列表内容区上边界
constexpr float kHeaderH    = 30.f;               // 模块标题行高
constexpr float kScrollStep = 36.f;               // 滚轮一格滚动像素

}  // namespace

ModuleEditor::ModuleEditor()
{
    m_modTitle.setCharacterSize(13);
    m_modTitle.setLetterSpacing(1.9f);
    m_modTitle.setColor(sf::Color(237, 239, 242, 120));

    auto makeNav = [](const char* text, float w, bool danger) {
        Button b;
        b.setText(text);
        b.setTextSize(12);
        b.setSize(sf::Vector2f(w, kBoxH));
        b.setGhost(true);
        b.setColors(danger ? sf::Color(255, 90, 78, 70) : sf::Color(255, 255, 255, 46),
                    danger ? sf::Color(255, 90, 78, 220) : sf::Color(255, 255, 255, 230),
                    danger ? sf::Color(255, 90, 78, 150) : sf::Color(255, 255, 255, 160));
        return b;
    };
    m_modDelBtn = makeNav("DEL", 84.f, true);
    m_modDelBtn.setCallback([this]() { setModOp(ModOp::DelModule, -1); });
    m_modAddBtn = makeNav("+ MODULE", 92.f, false);
    m_modAddBtn.setCallback([this]() { setModOp(ModOp::AddModule, -1); });
}

void ModuleEditor::setStatus(std::function<void(const std::string&)> cb) {
    m_setStatus = std::move(cb);
}

void ModuleEditor::clear() {
    m_modRows.clear();
    m_headerTexts.clear();
    m_headerRects.clear();
    m_headerContentY.clear();
    m_rowY.clear();
    m_scroll = 0.f;
    m_contentH = 0.f;
    m_openDropdown = -1;
    m_selModule = -1;
    m_modRebuildPending = false;
    m_modOp = ModOp::None;
    m_modOpExtra = -1;
}

// cfg → 重建模块标题列表 + 当前选中模块的字段行 + 布局。
// 只重建行控件，不置 needsPreview（模块结构变更不重建预览）。
void ModuleEditor::rebuild(ShipConfigIO::ShipDocument& doc, sf::Vector2f winSize) {
    const int keepSel = m_selModule;
    const float keepScroll = m_scroll;
    clear();
    m_doc = &doc;
    m_winSize = winSize;
    m_selModule = keepSel;
    m_scroll = keepScroll;

    const auto& mods = m_doc->cfg.modules;
    if (mods.empty()) {
        m_selModule = -1;
        m_def = nullptr;
        m_modTitle.setText(m_editMode == ModEditMode::Mount ? "NO MOUNTS" : "NO MODULE LOADED");
        layoutModEditor();
        return;
    }
    if (m_selModule < 0) m_selModule = 0;
    if (m_selModule >= static_cast<int>(mods.size()))
        m_selModule = static_cast<int>(mods.size()) - 1;

    m_headerTexts.reserve(mods.size());
    for (int i = 0; i < static_cast<int>(mods.size()); ++i) {
        const ShipModule& M = mods[i];
        const std::string role =
            enumOptionName(ModField::Role, enumCurrentIndex(M, ModField::Role, -1));
        std::string s = std::to_string(i + 1) + ". " +
                        (M.geom.name ? M.geom.name : "(unnamed)") + "  [" + role + "]";
        if (M.mirror) s += "  M";
        TextRender t;
        t.setCharacterSize(16);
        t.setLetterSpacing(1.05f);
        t.setText(s);
        m_headerTexts.push_back(std::move(t));
    }

    ShipModule& M = m_doc->cfg.modules[m_selModule];
    syncDerivedModule(M);
    const int mi = m_selModule;
    const std::string roleName =
        enumOptionName(ModField::Role, enumCurrentIndex(M, ModField::Role, -1));

    if (m_editMode == ModEditMode::Mount) {
        m_def = ModuleRegistry::get(M.geom.id);
        m_modTitle.setText("MOUNTS  ·  " + std::to_string(mods.size()));
        buildMountRows(M, mi);
    } else {
        m_def = nullptr;
        m_modTitle.setText(std::string("DEFINITION  ·  ") + roleName);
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
    if (M.role != ModuleRole::VerticalLauncher) {   // 垂发外形由槽数反推，固定为矩形
        addModEnum ("shape", mi, ModField::Shape, -1);
    }
    if (M.role != ModuleRole::Tank && M.role != ModuleRole::VerticalLauncher) {  // 长宽为派生量的角色不填
        addModInput("hw", mi, ModField::Hw, -1);
        if (M.role == ModuleRole::Engine)
            addModReadOnly("hh", "= hw (square)");
        else
            addModInput("hh", mi, ModField::Hh, -1);
    }
    if (M.role != ModuleRole::VerticalLauncher)
        addModInput("bottomHW", mi, ModField::BottomHW, -1);
    addModEnum ("material", mi, ModField::Material, -1);
    addModInput("thickness", mi, ModField::Thickness, -1);
    addModInput("color", mi, ModField::Color, -1);
    addModEnum ("type", mi, ModField::Type, -1);
    addModBool ("canCookoff", mi, ModField::CanCookoff, -1);

    // 炮塔/倾斜发射器：可选矩形弹药库/旋转结构（独立材质/厚度；与模块同向）
    if (M.role == ModuleRole::Gun || M.role == ModuleRole::Ciws ||
        M.role == ModuleRole::RailLauncher) {
        addModBool ("structure", mi, ModField::StructureEnabled, -1);
        addModInput("structW",   mi, ModField::StructureWidth, -1);
        addModInput("structL",   mi, ModField::StructureLength, -1);
        addModInput("structOff", mi, ModField::StructureOffset, -1);
        addModEnum ("structMat", mi, ModField::StructureMaterial, -1);
        addModInput("structT",   mi, ModField::StructureThickness, -1);
    }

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
            addModInput((p + " sprdAng(rad)").c_str(), mi, ModField::GunSlotSpreadPerp, s);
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
        addModInput("sprdAng(rad)", mi, ModField::CiwsSpreadPerp, -1);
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
    case ModuleRole::VerticalLauncher: {
        addModInput("cellsAcross", mi, ModField::VlsCellsAcross, -1);   // 横向槽数
        addModInput("cellsDeep",   mi, ModField::VlsCellsDeep, -1);     // 纵向槽数（第三维）
        addModInput("cellWidth",   mi, ModField::VlsCellWidth, -1);     // 槽位宽度
        addModInput("cellDepth",   mi, ModField::VlsCellDepth, -1);     // 槽深
        addModEnum ("mode",        mi, ModField::VlsMode, -1);          // 弹射方式
        addModInput("cooldown",    mi, ModField::VlsCooldown, -1);
        addModInput("frontArmor",  mi, ModField::ThicknessFront, -1);   // 正面甲厚（侧甲 = thickness）
        // 派生量：长/宽由槽数反推，只读
        const VlsDef& d = M.vls;
        const float side  = std::max(0.f, M.geom.thickness);
        const float front = (M.geom.thicknessFront >= 0.f) ? M.geom.thicknessFront : side;
        addModReadOnly("box", ValueParse::formatFloat(VlsLayout::Length_m(d, side)) + " x "
                           + ValueParse::formatFloat(VlsLayout::Depth_m(d, front)) + " m");
        addModReadOnly("width(3rd)", ValueParse::formatFloat(VlsLayout::Width_m(d, side)) + " m");
        addModReadOnly("cells", std::to_string(VlsLayout::CellCount(d)));
        break;
    }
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
    addModBool ("mirror",   mi, ModField::Mirror, -1);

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
    case ModuleRole::VerticalLauncher: {
        // 装填表：按玩家添加顺序，一格一种弹（坑位布局在装配时按此表重排）
        for (int s = 0; s < static_cast<int>(M.vls.load.size()); ++s) {
            const std::string p = "s" + std::to_string(s);
            addModEnum ((p + " missile").c_str(), mi, ModField::VlsLoadMissile, s);
            addModInput((p + " count").c_str(),  mi, ModField::VlsLoadCount, s);
            addModOp((p + " —").c_str(), "-slot", ModOp::DelVlsSlot, mi, s);
        }
        addModOp("slots —", "+slot", ModOp::AddVlsSlot, mi, -1);
        int loaded = 0;
        for (const auto& s : M.vls.load) loaded += s.count;
        addModReadOnly("loaded", std::to_string(loaded) + " rounds");
        break;
    }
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
    mt.mirror       = M->mirror;

    ShipModule nm;
    std::string err;
    if (!ModuleRegistry::resolveOne(nm, mt, &err)) {
        if (m_setStatus) m_setStatus(err);
        return;
    }
    if (m_onBeforeChange) m_onBeforeChange();
    *M = std::move(nm);
    if (m_setStatus) m_setStatus("");
}

void ModuleEditor::addModInput(const char* label, int mi, ModField f, int extra) {
    ModRow r;
    r.widget = ModWidget::Input;
    r.key = ModFieldKey{mi, f, extra};
    r.label.setText(label);
    r.label.setCharacterSize(14);
    r.label.setLetterSpacing(1.05f);
    r.label.setColor(sf::Color(237, 239, 242, 105));
    r.box.setBorderThickness(1.f);
    r.box.setBorderColor(sf::Color(255, 255, 255, 0));
    r.box.setFillColor(sf::Color(0, 0, 0, 0));
    r.box.setTextColor(sf::Color(237, 239, 242, 225));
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
    r.label.setCharacterSize(14);
    r.label.setLetterSpacing(1.05f);
    r.label.setColor(sf::Color(237, 239, 242, 105));
    r.btn.setText(modFieldString(*m_doc, mi, f, extra));
    r.btn.setTextSize(13);
    r.btn.setSize(sf::Vector2f(kModWidgetW, kModRowH));
    r.btn.setGhost(true);
    r.btn.setColors(sf::Color(255, 255, 255, 40), sf::Color(255, 255, 255, 225),
                    sf::Color(255, 255, 255, 150));
    const int rowIdx = static_cast<int>(m_modRows.size());
    r.btn.setCallback([this, rowIdx]() { toggleDropdown(rowIdx); });
    m_modRows.push_back(std::move(r));
}

void ModuleEditor::addModBool(const char* label, int mi, ModField f, int extra) {
    ModRow r;
    r.widget = ModWidget::BoolBtn;
    r.key = ModFieldKey{mi, f, extra};
    r.label.setText(label);
    r.label.setCharacterSize(14);
    r.label.setLetterSpacing(1.05f);
    r.label.setColor(sf::Color(237, 239, 242, 105));
    r.btn.setText(modFieldString(*m_doc, mi, f, extra));
    r.btn.setTextSize(13);
    r.btn.setSize(sf::Vector2f(kModWidgetW, kModRowH));
    r.btn.setGhost(true);
    r.btn.setColors(sf::Color(255, 255, 255, 40), sf::Color(255, 255, 255, 225),
                    sf::Color(255, 255, 255, 150));
    r.btn.setCallback([this, key = r.key]() { toggleModBool(key); });
    m_modRows.push_back(std::move(r));
}

void ModuleEditor::addModReadOnly(const char* label, const std::string& value) {
    ModRow r;
    r.widget = ModWidget::ReadOnly;
    r.label.setText(label);
    r.label.setCharacterSize(14);
    r.label.setLetterSpacing(1.05f);
    r.label.setColor(sf::Color(237, 239, 242, 105));
    r.value.setText(value);
    r.value.setCharacterSize(14);
    r.value.setLetterSpacing(1.05f);
    r.value.setColor(sf::Color(237, 239, 242, 200));
    m_modRows.push_back(std::move(r));
}

void ModuleEditor::addModOp(const char* label, const char* text, ModOp op, int mi, int extra) {
    ModRow r;
    r.widget = ModWidget::OpBtn;
    r.key = ModFieldKey{mi, ModField::Name, extra};
    r.label.setText(label);
    r.label.setCharacterSize(14);
    r.label.setLetterSpacing(1.05f);
    r.label.setColor(sf::Color(237, 239, 242, 105));
    r.btn.setText(text);
    r.btn.setTextSize(13);
    r.btn.setSize(sf::Vector2f(kModWidgetW, kModRowH));
    const bool del = (op == ModOp::DelGunSlot || op == ModOp::DelMagSlot);
    r.btn.setGhost(true);
    r.btn.setColors(del ? sf::Color(255, 90, 78, 70)   : sf::Color(255, 255, 255, 40),
                    del ? sf::Color(255, 90, 78, 220)  : sf::Color(255, 255, 255, 225),
                    del ? sf::Color(255, 90, 78, 150)  : sf::Color(255, 255, 255, 150));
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
    const std::string current = modFieldString(*m_doc, key.module, key.field, key.extra);
    if (text == current) {
        row->box.setText(current);
        return;
    }
    if (m_onBeforeChange) m_onBeforeChange();

    std::string err;
    if (!applyModField(*m_doc, key.module, key.field, key.extra, text, err)) {
        if (m_setStatus) m_setStatus(err);
        row->box.setText(modFieldString(*m_doc, key.module, key.field, key.extra));
        return;
    }
    if (m_setStatus) m_setStatus("");
    row->box.setText(modFieldString(*m_doc, key.module, key.field, key.extra));

    ShipModule* M = modAt(*m_doc, key.module);
    const bool rackChanged =
        M && M->role == ModuleRole::Tank && key.field == ModField::TankRack;
    const bool engineHw = M && M->role == ModuleRole::Engine && key.field == ModField::Hw;
    const bool tankSize = M && M->role == ModuleRole::Tank &&
                          (key.field == ModField::Hw || key.field == ModField::Hh);
    // 垂发：几何/装填变化都会改派生量（长宽、坑位数、实际容纳量）→ 重建行刷新只读显示
    const bool vlsDerived = M && M->role == ModuleRole::VerticalLauncher &&
                            (key.field == ModField::VlsCellsAcross ||
                             key.field == ModField::VlsCellsDeep ||
                             key.field == ModField::VlsCellWidth ||
                             key.field == ModField::VlsCellDepth ||
                             key.field == ModField::VlsMode ||
                             key.field == ModField::VlsLoadCount ||
                             key.field == ModField::Thickness ||
                             key.field == ModField::ThicknessFront);
    const bool derivedChanged =
        key.field == ModField::Name || rackChanged || engineHw || tankSize || vlsDerived;

    if (M) syncDerivedModule(*M);
    if (derivedChanged) m_modRebuildPending = true;
    else                m_needsPreview = true;
    if (rackChanged || engineHw || tankSize) m_needsPreview = true;
}

void ModuleEditor::toggleDropdown(int rowIdx) {
    if (m_openDropdown == rowIdx) { m_openDropdown = -1; return; }
    if (rowIdx >= 0 && rowIdx < static_cast<int>(m_modRows.size()))
        m_openDropdown = rowIdx;
}

sf::FloatRect ModuleEditor::dropdownRect(int rowIdx) const {
    const float rowY = (rowIdx >= 0 && rowIdx < static_cast<int>(m_rowY.size()))
                           ? m_rowY[static_cast<size_t>(rowIdx)] : 0.f;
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
        return true;
    }
    if (event.is<sf::Event::MouseWheelScrolled>()) return true;
    if (event.is<sf::Event::MouseMoved>()) return false;
    const auto* mb = event.getIf<sf::Event::MouseButtonPressed>();
    if (!mb || mb->button != sf::Mouse::Button::Left) return true;

    const int rowIdx = m_openDropdown;
    const ModFieldKey& key = m_modRows[rowIdx].key;
    sf::FloatRect menu = dropdownRect(rowIdx);
    const sf::Vector2f p(static_cast<float>(mb->position.x), static_cast<float>(mb->position.y));
    if (!menu.contains(p)) { m_openDropdown = -1; return true; }

    int item = static_cast<int>((p.y - menu.position.y) / kModRowH);
    if (item < 0 || item >= enumOptionCount(key.field, magCand())) { m_openDropdown = -1; return true; }

    ShipModule* M = modAt(*m_doc, key.module);
    if (!M) { m_openDropdown = -1; return true; }
    m_openDropdown = -1;

    if (key.field == ModField::MountDef) {
        if (item == enumCurrentIndex(*M, ModField::MountDef, -1, magCand())) return true;
        UiSound::playClick();
        applyMountDef(key.module, item);
        m_modRebuildPending = true;
        m_needsPreview = true;
        return true;
    }

    if (item == enumCurrentIndex(*M, key.field, key.extra, magCand())) return true;
    UiSound::playClick();
    if (m_onBeforeChange) m_onBeforeChange();
    const bool structural = enumApplyIndex(*M, key.field, key.extra, item, magCand());
    syncDerivedModule(*M);
    m_needsPreview = true;
    if (structural) {
        m_modRebuildPending = true;
    } else {
        if (ModRow* r = findModRow(key.module, key.field, key.extra))
            r->btn.setText(modFieldString(*m_doc, key.module, key.field, key.extra));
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
    panel.setFillColor(sf::Color(8, 9, 11, 248));
    panel.setOutlineColor(sf::Color(255, 255, 255, 70));
    panel.setOutlineThickness(1.f);
    window.draw(panel);

    const int cur = enumCurrentIndex(*M, row.key.field, row.key.extra, magCand());
    const int n = enumOptionCount(row.key.field, magCand());
    for (int i = 0; i < n; ++i) {
        if (i == cur) {
            sf::RectangleShape hl(sf::Vector2f(kModWidgetW, kModRowH));
            hl.setPosition({menu.position.x, menu.position.y + i * kModRowH});
            hl.setFillColor(sf::Color(255, 255, 255, 20));
            window.draw(hl);
        }
        TextRender t;
        t.setText(enumOptionName(row.key.field, i, magCand()));
        t.setCharacterSize(13);
        t.setLetterSpacing(1.05f);
        t.setColor(i == cur ? sf::Color(255, 145, 135, 250)
                            : sf::Color(237, 239, 242, 165));
        t.setPosition({menu.position.x + 8.f, menu.position.y + i * kModRowH + 8.f});
        t.draw(window);
    }
}

void ModuleEditor::toggleModBool(const ModFieldKey& key) {
    if (!m_doc) return;
    ShipModule* M = modAt(*m_doc, key.module);
    if (!M) return;
    if (key.field != ModField::CanCookoff &&
        key.field != ModField::MagCanBeamRiding &&
        key.field != ModField::Mirror &&
        key.field != ModField::StructureEnabled) return;
    if (m_onBeforeChange) m_onBeforeChange();
    switch (key.field) {
    case ModField::CanCookoff:      M->canCookoff = !M->canCookoff; break;
    case ModField::MagCanBeamRiding: M->magazine.canBeamRiding = !M->magazine.canBeamRiding; break;
    case ModField::Mirror:          M->mirror = !M->mirror; break;
    case ModField::StructureEnabled: M->geom.attachment.enabled = !M->geom.attachment.enabled; break;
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
        m_needsPreview = true;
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
            if (m_onBeforeChange) m_onBeforeChange();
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
        if (m_onBeforeChange) m_onBeforeChange();
        mods.push_back(std::move(m));
        m_selModule = static_cast<int>(mods.size()) - 1;
        m_modRebuildPending = true;
        break;
    }
    case ModOp::DelModule:
        m_needsPreview = true;
        if (m_selModule >= 0 && m_selModule < static_cast<int>(mods.size())) {
            if (m_onBeforeChange) m_onBeforeChange();
            mods.erase(mods.begin() + m_selModule);
            if (mods.empty()) m_selModule = -1;
            else if (m_selModule >= static_cast<int>(mods.size()))
                m_selModule = static_cast<int>(mods.size()) - 1;
            m_modRebuildPending = true;
        }
        break;
    case ModOp::AddGunSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M) {
            if (m_onBeforeChange) m_onBeforeChange();
            M->gun.slots.push_back(AmmoSlot{});
            m_modRebuildPending = true;
        }
        break;
    }
    case ModOp::DelGunSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M && extra >= 0 && extra < static_cast<int>(M->gun.slots.size())) {
            if (m_onBeforeChange) m_onBeforeChange();
            M->gun.slots.erase(M->gun.slots.begin() + extra);
            m_modRebuildPending = true;
        }
        break;
    }
    case ModOp::AddMagSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (!M) break;
        MagazineDef::Slot s;
        const char* id = nullptr;
        if (const std::vector<const char*>* cand = magCand()) id = cand->front();
        else if (!MissileRegistry::ids().empty()) id = MissileRegistry::ids().front().c_str();
        if (const MissileAmmoType* def = id ? MissileRegistry::get(id) : nullptr) {
            s.missileId = def->id;
            s.ammo      = *def;
        }
        s.count = 1;
        if (m_onBeforeChange) m_onBeforeChange();
        M->magazine.slots.push_back(std::move(s));
        m_modRebuildPending = true;
        break;
    }
    case ModOp::DelMagSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M && extra >= 0 && extra < static_cast<int>(M->magazine.slots.size())) {
            if (m_onBeforeChange) m_onBeforeChange();
            M->magazine.slots.erase(M->magazine.slots.begin() + extra);
            m_modRebuildPending = true;
        }
        break;
    }
    case ModOp::DelCandidate: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M && extra >= 0 && extra < static_cast<int>(M->magazine.candidates.size())) {
            if (m_onBeforeChange) m_onBeforeChange();
            M->magazine.candidates.erase(M->magazine.candidates.begin() + extra);
            m_modRebuildPending = true;
        }
        break;
    }
    case ModOp::AddVlsSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (!M) break;
        VlsLoadSlot s;
        const auto& ids = MissileRegistry::ids();
        if (!ids.empty()) {
            if (const MissileAmmoType* def = MissileRegistry::get(ids.front().c_str())) {
                s.missileId = def->id;
                s.ammo      = *def;
            }
        }
        s.count = 1;
        if (m_onBeforeChange) m_onBeforeChange();
        M->vls.load.push_back(std::move(s));
        m_modRebuildPending = true;
        break;
    }
    case ModOp::DelVlsSlot: {
        ShipModule* M = modAt(*m_doc, m_selModule);
        if (M && extra >= 0 && extra < static_cast<int>(M->vls.load.size())) {
            if (m_onBeforeChange) m_onBeforeChange();
            M->vls.load.erase(M->vls.load.begin() + extra);
            m_modRebuildPending = true;
        }
        break;
    }
    default: break;
    }
}

float ModuleEditor::contentTop() const { return kModRowTop; }

float ModuleEditor::contentBottom() const {
    return (m_winSize.y > 120.f) ? m_winSize.y - 100.f : kModRowTop + 10.f;
}

sf::FloatRect ModuleEditor::contentArea() const {
    const float h = std::max(10.f, contentBottom() - contentTop());
    return sf::FloatRect(sf::Vector2f(kPanelX, contentTop()),
                         sf::Vector2f(kPreviewLeft - kPanelX - 14.f, h));
}

// 列表 + 手风琴：标题行依次排；选中模块的字段行紧跟其标题行；整体按 m_scroll 上移。
void ModuleEditor::layoutModEditor() {
    m_modTitle.setPosition(sf::Vector2f(kPanelX, kModNavTop - 32.f));
    if (showNav()) {
        m_modDelBtn.setPosition({kPanelX, kModNavTop});
        m_modAddBtn.setPosition({kPanelX + 92.f, kModNavTop});
    }

    const sf::FloatRect ca = contentArea();
    const int n = static_cast<int>(m_headerTexts.size());
    m_headerRects.assign(static_cast<size_t>(n), sf::FloatRect());
    m_headerContentY.assign(static_cast<size_t>(n), 0.f);
    m_rowY.assign(m_modRows.size(), 0.f);
    std::vector<float> rowCY(m_modRows.size(), 0.f);

    float cy = 0.f;
    for (int i = 0; i < n; ++i) {
        m_headerContentY[static_cast<size_t>(i)] = cy;
        cy += kHeaderH + kModRowGap;
        if (i == m_selModule) {
            for (size_t r = 0; r < m_modRows.size(); ++r) {
                rowCY[r] = cy;
                cy += kModRowH + kModRowGap;
            }
        }
    }
    m_contentH = cy;

    const float viewH = ca.size.y;
    m_scroll = std::clamp(m_scroll, 0.f, std::max(0.f, m_contentH - viewH));
    const float top = ca.position.y - m_scroll;

    for (int i = 0; i < n; ++i) {
        const float sy = top + m_headerContentY[static_cast<size_t>(i)];
        m_headerRects[static_cast<size_t>(i)] =
            sf::FloatRect(sf::Vector2f(ca.position.x, sy),
                          sf::Vector2f(ca.size.x, kHeaderH));
        m_headerTexts[static_cast<size_t>(i)].setPosition(
            sf::Vector2f(ca.position.x + 8.f, sy + 7.f));
    }
    for (size_t r = 0; r < m_modRows.size(); ++r) {
        ModRow& row = m_modRows[r];
        const float sy = top + rowCY[r];
        m_rowY[r] = sy;
        row.label.setPosition({kPanelX, sy + 7.f});
        switch (row.widget) {
        case ModWidget::Input:
            row.box.setSize(sf::Vector2f(kModWidgetW, kModRowH));
            row.box.setCenter({kModWidgetX + kModWidgetW * 0.5f, sy + kModRowH * 0.5f});
            break;
        case ModWidget::EnumBtn:
        case ModWidget::BoolBtn:
        case ModWidget::OpBtn:
            row.btn.setSize(sf::Vector2f(kModWidgetW, kModRowH));
            row.btn.setPosition({kModWidgetX, sy});
            break;
        case ModWidget::ReadOnly:
            row.value.setPosition({kModWidgetX, sy + 7.f});
            break;
        }
    }
    m_statusY = contentBottom();
}

void ModuleEditor::scrollBy(float dy) {
    const float viewH = contentArea().size.y;
    const float maxS = std::max(0.f, m_contentH - viewH);
    const float s = std::clamp(m_scroll + dy, 0.f, maxS);
    if (s == m_scroll) return;
    m_scroll = s;
    layoutModEditor();
}

void ModuleEditor::ensureSelectedVisible() {
    if (m_selModule < 0 ||
        m_selModule >= static_cast<int>(m_headerContentY.size())) return;
    const float viewH = contentArea().size.y;
    const float hTop = m_headerContentY[static_cast<size_t>(m_selModule)];
    const float hBot = hTop + kHeaderH;
    float s = m_scroll;
    if (hTop - s < 0.f)               s = hTop;
    else if (hBot - s > viewH)        s = hBot - viewH;
    s = std::clamp(s, 0.f, std::max(0.f, m_contentH - viewH));
    if (s == m_scroll) return;
    m_scroll = s;
    layoutModEditor();
}

void ModuleEditor::scrollSelectedToTop() {
    if (m_selModule < 0 ||
        m_selModule >= static_cast<int>(m_headerContentY.size())) return;
    const float viewH = contentArea().size.y;
    const float maxS = std::max(0.f, m_contentH - viewH);
    const float s = std::clamp(m_headerContentY[static_cast<size_t>(m_selModule)] - 2.f,
                               0.f, maxS);
    if (s == m_scroll) return;
    m_scroll = s;
    layoutModEditor();
}

void ModuleEditor::selectFromList(int mi) {
    if (!m_doc || mi < 0 || mi >= static_cast<int>(m_doc->cfg.modules.size())) return;
    if (mi == m_selModule) { commitFocused(); ensureSelectedVisible(); return; }
    commitFocused();
    m_selModule = mi;
    m_openDropdown = -1;
    rebuild(*m_doc, m_winSize);
    scrollSelectedToTop();
}

void ModuleEditor::commitFocused() {
    for (auto& r : m_modRows)
        if (r.widget == ModWidget::Input && r.box.isFocused()) r.box.setFocused(false);
}

void ModuleEditor::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    if (!m_doc) return;

    bool consumed = false;
    if (m_openDropdown >= 0) consumed = handleDropdownEvent(event);
    if (!consumed) {
        if (showNav()) {
            m_modDelBtn.handleEvent(event, window);
            m_modAddBtn.handleEvent(event, window);
        }

        const sf::FloatRect ca = contentArea();

        if (const auto* mw = event.getIf<sf::Event::MouseWheelScrolled>()) {
            if (mw->wheel == sf::Mouse::Wheel::Vertical) {
                const sf::Vector2f p(static_cast<float>(mw->position.x),
                                     static_cast<float>(mw->position.y));
                if (ca.contains(p)) scrollBy(-mw->delta * kScrollStep);
            }
        }

        const auto* mb = event.getIf<sf::Event::MouseButtonPressed>();
        if (mb && mb->button == sf::Mouse::Button::Left) {
            const sf::Vector2f p(static_cast<float>(mb->position.x),
                                 static_cast<float>(mb->position.y));
            if (ca.contains(p)) {
                bool headerHit = false;
                for (int i = 0; i < static_cast<int>(m_headerRects.size()); ++i) {
                    if (m_headerRects[static_cast<size_t>(i)].contains(p)) {
                        UiSound::playClick();
                        selectFromList(i);
                        headerHit = true;
                        break;
                    }
                }
                if (!headerHit) {
                    for (auto& r : m_modRows)
                        if (r.widget == ModWidget::EnumBtn || r.widget == ModWidget::BoolBtn ||
                            r.widget == ModWidget::OpBtn)
                            r.btn.handleEvent(event, window);
                    for (auto& r : m_modRows)
                        if (r.widget == ModWidget::Input)
                            r.box.handleEvent(event, window);
                }
            } else {
                for (auto& r : m_modRows)
                    if (r.widget == ModWidget::Input) r.box.setFocused(false);
            }
        } else {
            for (auto& r : m_modRows)
                if (r.widget == ModWidget::EnumBtn || r.widget == ModWidget::BoolBtn ||
                    r.widget == ModWidget::OpBtn)
                    r.btn.handleEvent(event, window);
            for (auto& r : m_modRows)
                if (r.widget == ModWidget::Input)
                    r.box.handleEvent(event, window);
        }
    }

    const int selBefore = m_selModule;
    applyModOps();
    if (m_modRebuildPending) {
        m_modRebuildPending = false;
        rebuild(*m_doc, m_winSize);
        if (m_selModule != selBefore) scrollSelectedToTop();
        else                          ensureSelectedVisible();
    }
}

bool ModuleEditor::consumeNeedsPreview() {
    const bool d = m_needsPreview;
    m_needsPreview = false;
    return d;
}

void ModuleEditor::selectModule(int mi) { selectFromList(mi); }

bool ModuleEditor::isEditingText() const {
    if (m_openDropdown >= 0) return true;
    for (const auto& r : m_modRows)
        if (r.widget == ModWidget::Input && r.box.isFocused()) return true;
    return false;
}

void ModuleEditor::drawContent(sf::RenderWindow& window) {
    const sf::FloatRect ca = contentArea();
    if (ca.size.y <= 1.f || ca.size.x <= 1.f) return;

    const sf::Vector2u ws = window.getSize();
    const sf::View old = window.getView();
    sf::View cv(sf::FloatRect(ca.position, ca.size));
    cv.setViewport(sf::FloatRect(
        sf::Vector2f(ca.position.x / static_cast<float>(ws.x),
                     ca.position.y / static_cast<float>(ws.y)),
        sf::Vector2f(ca.size.x / static_cast<float>(ws.x),
                     ca.size.y / static_cast<float>(ws.y))));
    window.setView(cv);

    for (int i = 0; i < static_cast<int>(m_headerRects.size()); ++i) {
        const sf::FloatRect& r = m_headerRects[static_cast<size_t>(i)];
        sf::RectangleShape bg(r.size);
        bg.setPosition(r.position);
        bg.setFillColor(i == m_selModule ? sf::Color(255, 145, 135, 18)
                                         : sf::Color(255, 255, 255, 4));
        window.draw(bg);
        if (i == m_selModule) {
            sf::RectangleShape accent(sf::Vector2f(2.f, r.size.y));
            accent.setPosition(r.position);
            accent.setFillColor(sf::Color(255, 145, 135, 235));
            window.draw(accent);
        }
        UiTheme::drawHLine(window, r.position.x, r.position.x + r.size.x,
                           r.position.y + r.size.y, sf::Color(255, 255, 255, 20), 1.f);
        m_headerTexts[static_cast<size_t>(i)].setColor(
            i == m_selModule ? sf::Color(255, 145, 135, 250)
                             : sf::Color(237, 239, 242, 145));
        m_headerTexts[static_cast<size_t>(i)].draw(window);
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

    window.setView(old);
}

void ModuleEditor::drawScrollbar(sf::RenderWindow& window) {
    const sf::FloatRect ca = contentArea();
    const float viewH = ca.size.y;
    if (m_contentH <= viewH + 0.5f) return;
    const float x = ca.position.x + ca.size.x + 2.f;
    const float w = 4.f;
    sf::RectangleShape track(sf::Vector2f(w, viewH));
    track.setPosition({x, ca.position.y});
    track.setFillColor(sf::Color(255, 255, 255, 8));
    window.draw(track);

    const float thumbH = std::max(16.f, viewH * viewH / m_contentH);
    const float maxS = m_contentH - viewH;
    const float t = (maxS > 0.f) ? (m_scroll / maxS) : 0.f;
    sf::RectangleShape thumb(sf::Vector2f(w, thumbH));
    thumb.setPosition({x, ca.position.y + t * (viewH - thumbH)});
    thumb.setFillColor(sf::Color(237, 239, 242, 110));
    window.draw(thumb);
}

void ModuleEditor::render(sf::RenderWindow& window) {
    m_modTitle.draw(window);
    if (showNav()) {
        m_modDelBtn.render(window);
        m_modAddBtn.render(window);
    }
    drawContent(window);
    drawScrollbar(window);
    drawDropdown(window);   // 下拉菜单置顶绘制（屏幕坐标）
}

void ModuleEditor::layout(sf::Vector2f winSize) {
    m_winSize = winSize;
    layoutModEditor();
}
