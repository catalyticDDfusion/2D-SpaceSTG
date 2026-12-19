#include "TerminalHud.h"
#include "core/audio/UiSound.h"
#include "../../core/Palette.h"
#include "../UiTheme.h"
#include "../layout/DefaultLayout.h"
#include "../UiMath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

namespace S = TerminalHudStyle;

// ── 配色角色：与全局同一套四档 alpha（surface / trace / label / emph）──
sf::Color valueC()   { return Palette::alpha(Palette::WHITE, Palette::A_EMPH); }
sf::Color labelC()   { return Palette::alpha(Palette::WHITE, Palette::A_LABEL); }
sf::Color muteC()    { return Palette::alpha(Palette::WHITE, Palette::A_TRACE); }
sf::Color surfaceC() { return Palette::alpha(Palette::WHITE, Palette::A_SURFACE); }
sf::Color alarmC()   { return Palette::alpha(Palette::RED,  Palette::A_EMPH); }
sf::Color lostC()    { return Palette::alpha(Palette::RED,  Palette::A_TRACE); }

// 弹药行的三阶 alpha：未选中（trace）/ 选中（label）/ 正在改变（emph）
sf::Color rowTierC(bool selectable, bool selected, bool changing) {
    if (changing) return Palette::alpha(Palette::WHITE, Palette::A_EMPH);
    if (selectable && !selected) return Palette::alpha(Palette::WHITE, Palette::A_TRACE);
    return Palette::alpha(Palette::WHITE, Palette::A_LABEL);
}

// 按钮二态：选中 = 暗一档的白底黑字；未选中 = 黑底（卡片底）白字；均无描边
sf::Color buttonFillC() { return Palette::alpha(Palette::BTN_PRESSED, 236); }
sf::Color buttonInkC()  { return Palette::alpha(Palette::DARK_BASE, 240); }

// 关闭模块的内容：alpha 整体降一档（emph → label → trace → surface）
sf::Color dimmedC(sf::Color c) {
    if (c.a > Palette::A_LABEL) return Palette::alpha(c, Palette::A_LABEL);
    if (c.a > Palette::A_TRACE) return Palette::alpha(c, Palette::A_TRACE);
    if (c.a > Palette::A_SURFACE) return Palette::alpha(c, Palette::A_SURFACE);
    return c;
}

// 弹药读数：整数放得下就印整数，放不下改印百分比（两个分支都不压后面的列）
std::string ammoText(int value, int capacity, int intMax) {
    char buf[24];
    if (capacity > 0 && value > intMax)
        std::snprintf(buf, sizeof(buf), "%d%%", ui::percentCeil(value, capacity));
    else
        std::snprintf(buf, sizeof(buf), "%d", std::max(0, value));
    return std::string(buf);
}

// 屏内直角矩形 → 两个三角（a = 左上，b = 右下）
void appendQuad(sf::VertexArray& va, sf::Vector2f a, sf::Vector2f b, sf::Color c) {
    va.append(sf::Vertex{a, c});
    va.append(sf::Vertex{{b.x, a.y}, c});
    va.append(sf::Vertex{b, c});
    va.append(sf::Vertex{a, c});
    va.append(sf::Vertex{b, c});
    va.append(sf::Vertex{{a.x, b.y}, c});
}

}  // namespace

void ChangeFlash::update(float dt, int value) {
    if (!m_initialized) { m_initialized = true; m_last = value; return; }
    if (value != m_last) { m_last = value; m_timer = kHoldSeconds; }
    else if (m_timer > 0.f) m_timer = std::max(0.f, m_timer - dt);
}

TerminalHud::TerminalHud() = default;

void TerminalHud::setAnchor(sf::Vector2f bottomLeft) { m_anchor = bottomLeft; }

sf::Vector2f TerminalHud::screenOffset() const {
    return {m_anchor.x, m_anchor.y - m_height};   // 底对齐，内容多了向上长
}

void TerminalHud::clearLayout() {
    m_texts.clear();
    m_bars.clear();
    m_squares.clear();
    m_boxes.clear();
    m_rules.clear();
    m_hits.clear();
    m_y = 0.f;
}

void TerminalHud::addText(std::string text, float x, float yCenter, sf::Color color,
                          unsigned size, TextItem::Align align, float tracking) {
    if (text.empty()) return;
    TextItem it;
    it.text     = std::move(text);
    it.pos      = {x, yCenter};
    it.color    = color;
    it.size     = size;
    it.tracking = tracking;
    it.align    = align;
    m_texts.push_back(std::move(it));
}

void TerminalHud::addBar(float x, float yCenter, float remain, float queued, float lost,
                         sf::Color fill, sf::Color queuedC, sf::Color lostC) {
    BarItem bar;
    bar.rect    = sf::FloatRect({x, yCenter - S::BAR_H * 0.5f}, {S::BAR_W, S::BAR_H});
    bar.remain  = remain;
    bar.queued  = queued;
    bar.lost    = lost;
    bar.cFill   = fill;
    bar.cQueued = queuedC;
    bar.cLost   = lostC;
    m_bars.push_back(bar);
}

void TerminalHud::addHit(Hit::Kind kind, int a, int b, const sf::FloatRect& rect,
                         const char* id) {
    Hit hit;
    hit.kind = kind;
    hit.a    = a;
    hit.b    = b;
    hit.rect = rect;
    if (id) hit.id = id;
    m_hits.push_back(std::move(hit));
}

void TerminalHud::build(const TelemetrySnapshot& snap) {
    clearLayout();
    const float x0 = HUDLayout::PANEL_PAD;   // 内容左缘（卡片内坐标）
    m_y = S::CONTENT_TOP;

    // ── 标题行 ──
    addText("ARMAMENT", x0, HUDLayout::PANEL_HEADER_H * 0.5f, labelC(),
            S::TITLE_FONT, TextItem::Align::Left, S::TEXT_TRACKING);
    m_rules.push_back(HUDLayout::PANEL_HEADER_H);

    // 右端两个切换按钮：左 = MAN/AUTO，右 = ON/OFF；斜发只占右侧的启停按钮
    auto toggleButtonRect = [&](int col, float yc) {
        const float ctrlW = S::MODE_GROUP_W;
        const float bx0   = x0 + S::CONTENT_W - ctrlW;
        return sf::FloatRect(
            {bx0 + static_cast<float>(col) * (S::MODE_BTN_W + S::MODE_GROUP_GAP),
             yc - S::MODE_BTN_H * 0.5f},
            {S::MODE_BTN_W, S::MODE_BTN_H});
    };

    // 切换按钮显示当前值：ON = 白底黑字；OFF = 黑底白字（模块内容由所属区域降档）
    auto addToggleButton = [&](int col, float yc, const char* text, bool on,
                               Hit::Kind kind, int a, int b = 0) {
        if (!m_hovered) return;
        const sf::FloatRect r = toggleButtonRect(col, yc);
        if (on) m_boxes.push_back({r, buttonFillC()});
        addText(text, r.position.x + r.size.x * 0.5f, yc,
                on ? buttonInkC() : valueC(), S::BTN_FONT,
                TextItem::Align::Center, 1.f);
        addHit(kind, a, b, r);
    };

    // ── 左：交战模式（MAN/AUTO 切换）；右：该武器组是否开火（ON/OFF 切换）──
    auto modeButtons = [&](WeaponGroup g, float yc) {
        const int gi = weaponGroupIndex(g);
        // MAN/AUTO 不是二态开关，始终白底黑字
        addToggleButton(0, yc, m_modePref[gi] == EngageMode::Manual ? "MAN" : "AUTO",
                        true, Hit::Kind::WeaponMode, gi);
        addToggleButton(1, yc, m_groupOn[gi] ? "ON" : "OFF", m_groupOn[gi],
                        Hit::Kind::WeaponEnable, gi);
    };

    // ── 分组标题行（可带模式按钮）与组分隔线 ──
    auto sectionLabel = [&](const char* label, bool withMode, WeaponGroup g) {
        const float yc = m_y + S::SECTION_H * 0.5f;
        addText(label, x0, yc, labelC(), S::SECTION_FONT,
                TextItem::Align::Left, S::TEXT_TRACKING);
        if (withMode) modeButtons(g, yc);
        m_y += S::SECTION_H;
    };
    auto sectionBreak = [&]() {
        m_y += S::SECTION_GAP;
        m_rules.push_back(m_y);
        m_y += S::SECTION_GAP;
    };
    bool hasSection = false;
    auto beginSection = [&]() {
        // 收起态没有顶部反舰/拦截模式行，第一段直接接标题栏，不再多叠一条分隔线。
        if (m_hovered || hasSection) sectionBreak();
        hasSection = true;
    };

    // ── ① 全局交战模式 ──
    if (m_hovered) {
        const struct { WeaponGroup g; const char* name; } globals[] = {
            {WeaponGroup::Interceptor, "INTERCEPT"},
            {WeaponGroup::AntiShip,    "ANTI-SHIP"},
        };
        for (const auto& gm : globals) sectionLabel(gm.name, true, gm.g);
    }

    // ── ② 斜发：组名（组尾 ON/OFF 切换按钮）+ 每个发射架一行 ──
    bool anyRailEnabled = false;
    for (const auto& rg : snap.railGroups)
        if (rg.enabled) { anyRailEnabled = true; break; }
    if (!snap.railGroups.empty() && (m_hovered || anyRailEnabled)) {
        beginSection();
        sectionLabel("RAIL", false, WeaponGroup::Interceptor);
        bool firstRailGroup = true;
        for (int g = 0; g < static_cast<int>(snap.railGroups.size()); ++g) {
            const auto& rg = snap.railGroups[static_cast<std::size_t>(g)];
            if (!m_hovered && !rg.enabled) continue;
            if (!firstRailGroup) m_y += 6.f;
            firstRailGroup = false;

            const auto tone = [&](sf::Color c) { return rg.enabled ? c : dimmedC(c); };
            const float gy = m_y + S::ROW_H * 0.5f;
            addText(rg.name && *rg.name ? rg.name : "--", x0, gy, tone(valueC()),
                    S::ROW_FONT, TextItem::Align::Left, 1.f);
            addToggleButton(1, gy, rg.enabled ? "ON" : "OFF", rg.enabled,
                            Hit::Kind::RailToggle, g, rg.enabled ? 0 : 1);
            m_y += S::ROW_H;

            int rowIdx = 0;
            for (int li = 0; li < static_cast<int>(snap.railLaunchers.size()); ++li) {
                const auto& r = snap.railLaunchers[static_cast<std::size_t>(li)];
                if (r.groupId != g) continue;
                ++rowIdx;

                const bool hot = (li < static_cast<int>(m_railFlash.size())) &&
                                 m_railFlash[static_cast<std::size_t>(li)].active();
                const sf::Color rowCol = tone(r.alive ? rowTierC(false, true, hot) : lostC());
                const float yc = m_y + S::ROW_H * 0.5f;

                // 行标：组内第几台（A/B/C…）
                char label[8];
                std::snprintf(label, sizeof(label), "%c", static_cast<char>(
                    'A' + (rowIdx - 1) % S::RACK_LABEL_LETTERS));
                addText(label, x0, yc, rowCol, S::ROW_FONT, TextItem::Align::Left, 1.f);

                // 剩余满架数 + 方块（≤8 块一排；超出按比例，余量画空心）
                const int racks     = r.reloads;
                const int rackTotal = r.reloadsMax;
                addText(std::to_string(racks), x0 + S::COL_RACK_NUM_R, yc, rowCol,
                        S::ROW_FONT, TextItem::Align::Right, 1.f);
                {
                    int  squareCount = std::clamp(racks, 0, S::MAX_RACK_SQUARES);
                    bool partial     = false;
                    if (rackTotal > S::MAX_RACK_SQUARES) {
                        const float exact = static_cast<float>(racks) *
                                            static_cast<float>(S::MAX_RACK_SQUARES) /
                                            static_cast<float>(rackTotal);
                        squareCount = std::clamp(static_cast<int>(std::floor(exact)),
                                                 0, S::MAX_RACK_SQUARES);
                        partial = (exact - static_cast<float>(squareCount) > S::RACK_PARTIAL_EPS) &&
                                  (squareCount < S::MAX_RACK_SQUARES);
                    }
                    const int total = squareCount + (partial ? 1 : 0);
                    const float sq0 = x0 + S::COL_RACK_X;
                    for (int k = 0; k < total; ++k) {
                        const bool hollow = partial && (k == total - 1);
                        const sf::FloatRect sr(
                            {sq0 + static_cast<float>(k) * (S::RACK_SQUARE + S::RACK_GAP),
                             yc - S::RACK_SQUARE * 0.5f},
                            {S::RACK_SQUARE, S::RACK_SQUARE});
                        m_squares.push_back({sr, rowCol, hollow});
                    }
                }

                // 弹数
                addText(ammoText(r.rounds, r.capacity, 99), x0 + S::COL_COUNT_R, yc,
                        rowCol, S::ROW_FONT, TextItem::Align::Right, 1.f);

                // 弹药条：装填时显示进度，否则显示余量
                {
                    float remain = 0.f;
                    if (r.capacity > 0) {
                        remain = r.reloading
                               ? std::clamp(r.reloadProgress, 0.f, 1.f)
                               : std::clamp(static_cast<float>(r.rounds) /
                                            static_cast<float>(r.capacity), 0.f, 1.f);
                    }
                    addBar(x0 + S::COL_BAR_X, yc, remain, 0.f, 0.f,
                           rowCol, tone(muteC()), tone(lostC()));
                }

                // 状态词：只有 RELOAD / EMPTY
                if (m_hovered && r.alive) {
                    if (r.reloading)
                        addText("RELOAD", x0 + S::COL_STATUS_X, yc, tone(valueC()),
                                S::BTN_FONT, TextItem::Align::Left, S::TEXT_TRACKING);
                    else if (r.rounds <= 0)
                        addText("EMPTY", x0 + S::COL_STATUS_X, yc, tone(alarmC()),
                                S::BTN_FONT, TextItem::Align::Left, S::TEXT_TRACKING);
                }
                m_y += S::ROW_H;
            }
        }
    }

    // ── ③ 导弹池：垂发 / 水平 ──
    auto poolSection = [&](const char* title,
                           const std::vector<TelemetrySnapshot::MissilePoolStatus>& pools,
                           std::vector<ChangeFlash>& flashes) {
        if (pools.empty()) return;
        const bool asmOn = m_groupOn[weaponGroupIndex(WeaponGroup::AntiShip)];
        const bool intOn = m_groupOn[weaponGroupIndex(WeaponGroup::Interceptor)];
        const auto rowSelected = [&](const TelemetrySnapshot::MissilePoolStatus& p) {
            return (p.asmSelected && asmOn) || (p.interceptorSelected && intOn);
        };
        if (!m_hovered) {
            bool anyVisible = false;
            for (const auto& p : pools)
                if (rowSelected(p)) { anyVisible = true; break; }
            if (!anyVisible) return;
        }
        beginSection();
        sectionLabel(title, false, WeaponGroup::Interceptor);
        if (m_hovered)
            addText("LMB ASM   RMB INT", x0 + S::COL_COUNT_R, m_y - S::SECTION_H * 0.5f,
                    labelC(), S::SECTION_FONT, TextItem::Align::Right, S::TEXT_TRACKING);

        for (int i = 0; i < static_cast<int>(pools.size()); ++i) {
            const auto& p = pools[static_cast<std::size_t>(i)];
            if (!m_hovered && !rowSelected(p)) continue;
            const bool hot = (i < static_cast<int>(flashes.size())) &&
                             flashes[static_cast<std::size_t>(i)].active();
            const bool active = (p.asmCandidate && asmOn) || (p.interceptorCandidate && intOn);
            const bool selected  = (p.asmSelected && asmOn) || (p.interceptorSelected && intOn);
            const float yc = m_y + S::ROW_H * 0.5f;
            const sf::Color rowCol = active ? rowTierC(true, selected, hot)
                                            : dimmedC(rowTierC(true, selected, hot));

            addText(p.name && *p.name ? p.name : "--", x0, yc, rowCol, S::ROW_FONT,
                    TextItem::Align::Left, 1.f);
            addText(ammoText(p.rounds, p.capacity, 999), x0 + S::COL_COUNT_R, yc,
                    rowCol, S::ROW_FONT,
                    TextItem::Align::Right, 1.f);

            float remain = 0.f, queued = 0.f, destroyed = 0.f;
            if (p.capacity > 0) {
                const float inv = 1.f / static_cast<float>(p.capacity);
                remain    = std::clamp(static_cast<float>(p.rounds) * inv, 0.f, 1.f);
                queued    = std::min(std::clamp(static_cast<float>(p.queued) * inv, 0.f, 1.f), remain);
                destroyed = std::min(std::clamp(static_cast<float>(p.destroyed) * inv, 0.f, 1.f),
                                     1.f - remain);
            }
            addBar(x0 + S::COL_BAR_X, yc, remain, queued, destroyed,
                   rowCol, active ? muteC() : dimmedC(muteC()),
                   active ? lostC() : dimmedC(lostC()));

            // 反舰 / 拦截任务标签（只在候选时出现；白底=该任务当前点名它）
            auto addRoleChip = [&](const char* label, float chipX, bool cand, bool sel,
                                   bool roleOn) {
                if (!cand) return;
                const sf::FloatRect r({chipX, yc - S::ROLE_CHIP_H * 0.5f},
                                      {S::ROLE_CHIP_W, S::ROLE_CHIP_H});
                if (sel) m_boxes.push_back({r, roleOn ? buttonFillC() : dimmedC(buttonFillC())});
                const sf::Color col = sel ? buttonInkC() : valueC();
                addText(label, r.position.x + r.size.x * 0.5f, yc,
                        roleOn ? col : dimmedC(col), S::ROLE_FONT,
                        TextItem::Align::Center, S::ROLE_TRACK);
            };
            if (m_hovered) {
                addRoleChip("ASM", x0 + S::COL_ROLE_ASM_X, p.asmCandidate, p.asmSelected, asmOn);
                addRoleChip("INT", x0 + S::COL_ROLE_INT_X, p.interceptorCandidate,
                            p.interceptorSelected, intOn);

                addHit(Hit::Kind::AmmoRow, p.asmCandidate ? 1 : 0,
                       p.interceptorCandidate ? 1 : 0,
                       sf::FloatRect({x0, m_y}, {S::CONTENT_W, S::ROW_H}), p.id);
            }
            m_y += S::ROW_H;
        }
    };
    poolSection("VLS", snap.vlsPools, m_vlsFlash);
    poolSection("HORIZ", snap.horizontalPools, m_horizFlash);

    // ── ④ 主炮：多门时只显示第一门（切槽命令作用于全部主炮）──
    if (!snap.mainGuns.empty()) {
        const auto& t  = snap.mainGuns.front();
        const bool gunOn = m_groupOn[weaponGroupIndex(WeaponGroup::Gun)];
        const bool hasSelected = t.currentSlot >= 0 &&
                                 t.currentSlot < static_cast<int>(t.slots.size());
        if (m_hovered || (gunOn && hasSelected)) {
            beginSection();
            const float headerYc = m_y + S::SECTION_H * 0.5f;
            sectionLabel("MAIN GUN", true, WeaponGroup::Gun);
            std::string aimText = "AIM ";
            aimText += (snap.aimModeLabel && *snap.aimModeLabel)
                           ? snap.aimModeLabel : "MANUAL";
            if (m_hovered) {
                const float aimRight = x0 + S::CONTENT_W - S::MODE_GROUP_W - S::AIM_BTN_GAP;
                const sf::FloatRect aimRect(
                    {aimRight - S::AIM_BTN_W, headerYc - S::MODE_BTN_H * 0.5f},
                    {S::AIM_BTN_W, S::MODE_BTN_H});
                m_boxes.push_back({aimRect, buttonFillC()});
                addText(aimText, aimRect.position.x + aimRect.size.x * 0.5f, headerYc,
                        buttonInkC(), S::BTN_FONT, TextItem::Align::Center, S::TEXT_TRACKING);
                addHit(Hit::Kind::AimMode, 0, 0, aimRect);
            } else {
                addText(aimText, x0 + S::COMPACT_CONTENT_W, headerYc,
                        valueC(), S::SECTION_FONT, TextItem::Align::Right, S::TEXT_TRACKING);
            }
            const auto tone = [&](sf::Color c) {
                return gunOn ? c : dimmedC(c);
            };

            const bool  on = t.alive;
            for (int i = 0; i < static_cast<int>(t.slots.size()); ++i) {
                if (!m_hovered && i != t.currentSlot) continue;
                const auto& s   = t.slots[static_cast<std::size_t>(i)];
                const bool  sel = (i == t.currentSlot);
                const bool  hot = (i < static_cast<int>(m_gunFlash.size())) &&
                                  m_gunFlash[static_cast<std::size_t>(i)].active();
                const float yc = m_y + S::ROW_H * 0.5f;
                const sf::Color rowCol = tone(on ? rowTierC(true, sel, hot) : lostC());

                addText(s.name && *s.name ? s.name : "--", x0, yc, rowCol, S::ROW_FONT,
                        TextItem::Align::Left, 1.f);

                const int rounds = static_cast<int>(s.ammo);
                const int cap    = static_cast<int>(s.capacity);
                addText(ammoText(rounds, cap, 9999), x0 + S::COL_COUNT_R, yc,
                        rowCol, S::ROW_FONT,
                        TextItem::Align::Right, 1.f);

                const float remain = (cap > 0)
                                   ? std::clamp(static_cast<float>(rounds) /
                                                static_cast<float>(cap), 0.f, 1.f)
                                   : 0.f;
                addBar(x0 + S::COL_BAR_X, yc, remain, 0.f, 0.f,
                       rowCol, tone(muteC()), tone(lostC()));

                if (m_hovered)
                    addHit(Hit::Kind::GunRow, i, 0,
                           sf::FloatRect({x0, m_y}, {S::CONTENT_W, S::ROW_H}));
                m_y += S::ROW_H;
            }
        }
    }

    // ── ⑤ 近防炮：逐门一行，模式为全组一个 ──
    if (!snap.ciwsGuns.empty() && (m_hovered || m_groupOn[weaponGroupIndex(WeaponGroup::Ciws)])) {
        beginSection();
        sectionLabel("CIWS", true, WeaponGroup::Ciws);
        const auto tone = [&](sf::Color c) {
            return m_groupOn[weaponGroupIndex(WeaponGroup::Ciws)] ? c : dimmedC(c);
        };

        for (int i = 0; i < static_cast<int>(snap.ciwsGuns.size()); ++i) {
            const auto& t = snap.ciwsGuns[static_cast<std::size_t>(i)];
            const bool hot = (i < static_cast<int>(m_ciwsFlash.size())) &&
                             m_ciwsFlash[static_cast<std::size_t>(i)].active();
            const float yc = m_y + S::ROW_H * 0.5f;
            const sf::Color rowCol = tone(t.alive ? rowTierC(false, true, hot) : lostC());

            char label[16];
            std::snprintf(label, sizeof(label), "CIWS-%d", i + 1);
            addText(label, x0, yc, rowCol, S::ROW_FONT,
                    TextItem::Align::Left, 1.f);

            const int rounds = t.slots.empty() ? 0 : static_cast<int>(t.slots.front().ammo);
            const int cap    = t.slots.empty() ? 0 : static_cast<int>(t.slots.front().capacity);
            addText(ammoText(rounds, cap, 9999), x0 + S::COL_COUNT_R, yc,
                    rowCol, S::ROW_FONT,
                    TextItem::Align::Right, 1.f);

            const float remain = (cap > 0)
                               ? std::clamp(static_cast<float>(rounds) /
                                            static_cast<float>(cap), 0.f, 1.f)
                               : 0.f;
            addBar(x0 + S::COL_BAR_X, yc, remain, 0.f, 0.f,
                   rowCol, tone(muteC()), tone(lostC()));
            m_y += S::ROW_H;
        }
    }

    m_height = m_y + HUDLayout::PANEL_PAD;
}

void TerminalHud::update(float dt, const TelemetrySnapshot& snap) {
    // OFF 不抹掉模式偏好：只有快照给出非 OFF 模式时才更新它
    for (int i = 0; i < kWeaponGroupCount; ++i) {
        m_groupOn[i] = (snap.weaponMode[i] != EngageMode::Off);
        if (m_groupOn[i])
            m_modePref[i] = snap.weaponMode[i];
    }

    // 变化提亮：先推进计时，再重建版面（各表与快照等长、下标对齐）
    advanceFlashes(m_railFlash, snap.railLaunchers, dt,
                   [](const TelemetrySnapshot::RailAmmoStatus& r) { return r.rounds; });
    advanceFlashes(m_vlsFlash, snap.vlsPools, dt,
                   [](const TelemetrySnapshot::MissilePoolStatus& p) { return p.rounds; });
    advanceFlashes(m_horizFlash, snap.horizontalPools, dt,
                   [](const TelemetrySnapshot::MissilePoolStatus& p) { return p.rounds; });

    // 主炮亮的是"第一门"的槽（与版面一致）
    static const std::vector<TelemetrySnapshot::SlotStatus> kNoSlots;
    const auto& gunSlots = snap.mainGuns.empty() ? kNoSlots : snap.mainGuns.front().slots;
    advanceFlashes(m_gunFlash, gunSlots, dt,
                   [](const TelemetrySnapshot::SlotStatus& s) {
                       return static_cast<int>(s.ammo);
                   });
    // 近防炮：每门只跟踪第一槽的弹数
    advanceFlashes(m_ciwsFlash, snap.ciwsGuns, dt,
                   [](const TelemetrySnapshot::TurretStatus& t) {
                       return t.slots.empty() ? 0 : static_cast<int>(t.slots.front().ammo);
                   });

    m_lastSnap = snap;
    build(snap);
}

void TerminalHud::updateHover(const sf::RenderWindow& window) {
    if (m_height <= 0.f) return;
    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    const sf::Vector2f currentOff = screenOffset();
    const float panelW = m_hovered ? TerminalHudStyle::PANEL_W
                                   : TerminalHudStyle::COMPACT_PANEL_W;
    const bool hovered = sf::FloatRect({currentOff.x, currentOff.y},
                                       {panelW, m_height}).contains(mouse);
    if (hovered != m_hovered) {
        m_hovered = hovered;
        build(m_lastSnap);
    }
}

void TerminalHud::render(sf::RenderWindow& window) {
    updateHover(window);
    const sf::Vector2f off = screenOffset();
    if (m_height <= 0.f) return;
    const float panelW = m_hovered ? TerminalHudStyle::PANEL_W
                                   : TerminalHudStyle::COMPACT_PANEL_W;
    const float contentW = m_hovered ? TerminalHudStyle::CONTENT_W
                                     : TerminalHudStyle::COMPACT_CONTENT_W;

    // ── 卡片底 + 描边（与菜单页同一套）──
    UiTheme::drawPanel(window, sf::FloatRect({off.x, off.y},
                                             {panelW, m_height}),
                       HUDLayout::PANEL_FILL, HUDLayout::PANEL_LINE, 1.f);

    // ── 实心矩形一帧一次 draw：底轨 / 条段 / 方块 / 分隔线 / 控件底 ──
    m_quads.clear();
    auto addRect = [&](const sf::FloatRect& r, sf::Color c) {
        const sf::Vector2f a{r.position.x + off.x, r.position.y + off.y};
        appendQuad(m_quads, a, {a.x + r.size.x, a.y + r.size.y}, c);
    };
    auto addOutline = [&](const sf::FloatRect& r, sf::Color c) {
        addRect({r.position, {r.size.x, 1.f}}, c);
        addRect({{r.position.x, r.position.y + r.size.y - 1.f}, {r.size.x, 1.f}}, c);
        addRect({r.position, {1.f, r.size.y}}, c);
        addRect({{r.position.x + r.size.x - 1.f, r.position.y}, {1.f, r.size.y}}, c);
    };

    for (const auto& b : m_bars) {
        const sf::FloatRect& r = b.rect;
        addRect(r, surfaceC());   // 底轨
        if (b.remain > 0.f)
            addRect({r.position, {r.size.x * b.remain, r.size.y}}, b.cFill);
        if (b.queued > 0.f) {
            const float x = r.position.x + r.size.x * (b.remain - b.queued);
            addRect({{x, r.position.y}, {r.size.x * b.queued, r.size.y}}, b.cQueued);
        }
        if (b.lost > 0.f) {
            const float x = r.position.x + r.size.x * (1.f - b.lost);
            addRect({{x, r.position.y}, {r.size.x * b.lost, r.size.y}}, b.cLost);
        }
    }
    for (const auto& s : m_squares) {
        if (s.hollow) addOutline(s.rect, s.color);
        else          addRect(s.rect, s.color);
    }
    for (float ry : m_rules)
        addRect({{HUDLayout::PANEL_PAD, ry}, {contentW, 1.f}},
                HUDLayout::PANEL_RULE);
    for (const auto& bx : m_boxes) addRect(bx.rect, bx.fill);
    if (m_quads.getVertexCount() > 0) window.draw(m_quads);

    // ── 文本池：内容相同的文字不重排字形 ──
    while (m_slots.size() < m_texts.size()) m_slots.emplace_back();
    for (std::size_t i = 0; i < m_texts.size(); ++i) {
        const TextItem& t = m_texts[i];
        TextRender&     g = m_slots[i];
        g.setCharacterSize(t.size);
        g.setLetterSpacing(t.tracking);
        g.setText(t.text);
        g.setColor(t.color);
        const sf::Vector2f p{t.pos.x + off.x, t.pos.y + off.y};
        switch (t.align) {
        case TextItem::Align::Left:
            g.setLeftCentered(p);
            break;
        case TextItem::Align::Right: {
            const float w = g.getLocalBounds().size.x;
            g.setLeftCentered({p.x - w, p.y});
            break;
        }
        case TextItem::Align::Center:
            g.setCentered(p);
            break;
        }
        g.draw(window);
    }
    if (m_slots.size() > m_texts.size()) m_slots.resize(m_texts.size());
}

bool TerminalHud::handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                              CommandQueue& out) {
    // 只关心左右键按下/抬起：其他事件不换算坐标、不遍历 hitbox
    const auto* press   = event.getIf<sf::Event::MouseButtonPressed>();
    const auto* release = event.getIf<sf::Event::MouseButtonReleased>();
    if (!press && !release) return false;
    const sf::Mouse::Button button = press ? press->button : release->button;
    if (button != sf::Mouse::Button::Left && button != sf::Mouse::Button::Right) return false;
    const bool rightButton = (button == sf::Mouse::Button::Right);

    updateHover(window);
    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    const sf::Vector2f off   = screenOffset();

    int hit = -1;
    for (int i = 0; i < static_cast<int>(m_hits.size()); ++i) {
        const Hit& h = m_hits[static_cast<std::size_t>(i)];
        if (h.rect.contains({mouse.x - off.x, mouse.y - off.y})) { hit = i; break; }
    }
    if (hit < 0) return false;
    const Hit& h = m_hits[static_cast<std::size_t>(hit)];
    if (rightButton && h.kind != Hit::Kind::AmmoRow) return true;

    // ★ 按下沿消费并立即给点击反馈：命中 HUD 的点击不许穿透成开火或锁定。
    //   实际命令仍在抬起沿发出，两态都算消费。
    if (press) {
        bool actionable = true;
        if (h.kind == Hit::Kind::AmmoRow)
            actionable = h.id != "" && (rightButton ? h.b != 0 : h.a != 0);
        else if (h.kind == Hit::Kind::WeaponMode || h.kind == Hit::Kind::WeaponEnable)
            actionable = (h.a >= 0 && h.a < kWeaponGroupCount);
        if (actionable) UiSound::playClick();
        return true;
    }

    switch (h.kind) {
    case Hit::Kind::WeaponMode: {
        if (h.a < 0 || h.a >= kWeaponGroupCount) break;
        m_modePref[h.a] = (m_modePref[h.a] == EngageMode::Manual)
                        ? EngageMode::Auto : EngageMode::Manual;
        // OFF 时只改模式偏好，不擅自开启；下次 ON 沿用它
        if (m_groupOn[h.a])
            out.push2(UICommandType::SetWeaponMode, h.a,
                      static_cast<int>(m_modePref[h.a]));
        break;
    }
    case Hit::Kind::WeaponEnable:
        if (h.a < 0 || h.a >= kWeaponGroupCount) break;
        out.push2(UICommandType::SetWeaponMode, h.a,
                  m_groupOn[h.a] ? static_cast<int>(EngageMode::Off)
                                 : static_cast<int>(m_modePref[h.a]));
        break;
    case Hit::Kind::RailToggle:
        out.push2(UICommandType::SetRailGroupEnabled, h.a, h.b);
        break;
    case Hit::Kind::AmmoRow:
        if (h.id.empty()) break;
        if (rightButton && h.b != 0) {
            out.push(UICommandType::InterceptorSelectAmmo, 0, 0.f, h.id.c_str());
        } else if (!rightButton && h.a != 0) {
            out.push(UICommandType::MissileSelectAmmo, 0, 0.f, h.id.c_str());
        }
        break;
    case Hit::Kind::GunRow:
        out.push(UICommandType::GunSelectSlot, h.a);
        break;
    case Hit::Kind::AimMode:
        out.push(UICommandType::CycleAimMode);
        break;
    }
    return true;
}
