#include "TerminalHud.h"
#include "../../core/Palette.h"
#include "../../core/Utility.h"
#include "../UiMath.h"          // ui::percentCeil
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

namespace S = TerminalHudStyle;

// ── 配色角色（与测试原型 HudColor 一致）──
sf::Color labelC()   { return Palette::alpha(Palette::BLUE, Palette::A_LABEL); }
sf::Color valueC()   { return Palette::alpha(Palette::BLUE, Palette::A_EMPH); }
sf::Color fillC()    { return Palette::alpha(Palette::BLUE, Palette::A_LABEL); }
sf::Color ghostC()   { return Palette::alpha(Palette::BLUE, Palette::A_TRACE); }
sf::Color surfaceC() { return Palette::alpha(Palette::BLUE, Palette::A_SURFACE); }
sf::Color alarmC()   { return Palette::alpha(Palette::RED,  Palette::A_EMPH); }
sf::Color lostC()    { return Palette::alpha(Palette::RED,  Palette::A_TRACE); }  // 被毁：浅红

// ── 字形 ──
inline constexpr const char* GLYPH_FULL  = "█";
inline constexpr const char* GLYPH_GHOST = "░";

// 一根弹药条的四段配色（斜发没有待发/被毁段 → 后两段不参与）
struct BarPaint {
    sf::Color fill;
    sf::Color queued;
    sf::Color lost;
    sf::Color frame;
};

// 没有主炮时的占位槽表（avoid 空指针 / 分支）
const std::vector<TelemetrySnapshot::SlotStatus> kNoGunSlots;

// ── 弹药池满装量 → 条的单位数：<24 一发一单位；≥24 起每翻四倍 +2，封顶 ──
int poolBarUnits(int capacity) {
    if (capacity < S::POOL_BAR_UNIT_START) return std::max(0, capacity);
    int quadruplings = 0;
    for (long long base = S::POOL_BAR_UNIT_START; base * 4 <= capacity; base *= 4)
        ++quadruplings;
    return std::min(S::POOL_BAR_UNIT_START + 2 * quadruplings, S::MAX_POOL_BAR_UNITS);
}

// 单位数 → 格数（每格两根竖条，向上取整）
int barsForUnits(int units) {
    if (units <= 0) return 0;
    return (units + S::MISSILE_BARS_PER_CELL - 1) / S::MISSILE_BARS_PER_CELL;
}

// 计数 → 点亮根数：满装必为满格（向上取整，value > 0 至少 1 根）
int fillCells(int value, int capacity, int total) {
    if (total <= 0 || capacity <= 0 || value <= 0) return 0;
    const long long num = static_cast<long long>(value) * total + capacity - 1;
    return std::min(total, static_cast<int>(num / capacity));
}

// 装填 / 备弹读数：放得进 intWidth 格就印整数，否则印百分比（含 %，pctWidth 格）。
// 两个宽度都是字符格数，由各段列位决定 ⇒ 两个分支都不会压到后面的弹药条。
std::string ammoReadout(int value, int capacity, int intWidth, int pctWidth) {
    char buf[16];
    int intMax = 1;
    for (int i = 0; i < intWidth; ++i) intMax *= 10;
    --intMax;
    if (capacity <= 0 || value <= intMax) {
        std::snprintf(buf, sizeof(buf), "%*d", intWidth, std::max(0, value));
    } else {
        std::snprintf(buf, sizeof(buf), "%*d%%", pctWidth - 1,
                      ui::percentCeil(value, capacity));
    }
    return buf;
}

std::string repeat(const char* glyph, int count) {
    std::string s;
    if (count <= 0) return s;
    for (int i = 0; i < count; ++i) s += glyph;
    return s;
}

const char* modeLabel(EngageMode m) {
    switch (m) {
    case EngageMode::Manual: return "MAN";
    case EngageMode::Off:    return "OFF";
    default:                 return "AUTO";
    }
}

}  // namespace

void ChangeFlash::update(float dt, int value) {
    if (!m_initialized) { m_initialized = true; m_last = value; return; }
    if (value != m_last) { m_last = value; m_timer = kHoldSeconds; }
    else if (m_timer > 0.f) m_timer = std::max(0.f, m_timer - dt);
}

TerminalHud::TerminalHud() {
    const sf::Font& font = getSharedFont();
    m_cellW = font.getGlyph(U'0', S::CHAR_SIZE, false).advance;

    // █ 墨迹满格 1.25em（30px@24），中括号只有 23.18px → 竖向压缩到括号高度再压比例
    const sf::Glyph& block   = font.getGlyph(U'\u2588', S::CHAR_SIZE, false);
    const sf::Glyph& bracket = font.getGlyph(U'[', S::CHAR_SIZE, false);
    m_inkH = bracket.bounds.size.y;
    m_barH = m_inkH * S::MISSILE_BAR_HEIGHT_RATIO;

    // ★ 字体缺字时墨迹高度为 0，压缩比会算成 inf/nan → 全部方块/竖条消失。
    //   这里退回"不压缩"，版面难看但不会画崩。
    if (m_inkH > 0.f && block.bounds.size.y > 0.f) {
        m_blockScale = m_inkH / block.bounds.size.y * S::MISSILE_BAR_HEIGHT_RATIO;
        m_blockDY    = bracket.bounds.position.y - block.bounds.position.y
                     + m_inkH * (1.f - S::MISSILE_BAR_HEIGHT_RATIO) * 0.5f;
    }

    // 架数槽用：两侧括号的墨迹左右偏移（让括号刚好括住方块）
    const sf::Glyph& closeGlyph = font.getGlyph(U']', S::CHAR_SIZE, false);
    m_openInkLeft  = bracket.bounds.position.x;
    m_openInkWidth = bracket.bounds.size.x;
    m_closeInkLeft = closeGlyph.bounds.position.x;

    // 矩形条要和括号墨迹对齐：量一次真实墨迹顶（Text 自带一个 ascent 偏移）
    sf::Text probe(font, "[", S::CHAR_SIZE);
    probe.setPosition({0.f, 0.f});
    m_inkTop = probe.getGlobalBounds().position.y;
}

void TerminalHud::setAnchor(sf::Vector2f bottomLeft) { m_anchor = bottomLeft; }

sf::Vector2f TerminalHud::screenOffset() const {
    return {m_anchor.x, m_anchor.y - m_height};   // 底对齐，内容多了向上长
}

void TerminalHud::clearLayout() {
    m_texts.clear();
    m_bars.clear();
    m_squares.clear();
    m_hits.clear();
    m_y = 0.f;
}

void TerminalHud::addText(std::string text, float x, float y, sf::Color color,
                          float scaleY, float dy) {
    if (text.empty()) return;
    TextItem it;
    it.text   = std::move(text);
    it.pos    = {x, y};
    it.color  = color;
    it.scaleY = scaleY;
    it.dy     = dy;
    m_texts.push_back(std::move(it));
}

void TerminalHud::addHit(Hit::Kind kind, int a, int b, float x, float y, float w, float h,
                         const char* id) {
    Hit hit;
    hit.kind = kind;
    hit.a    = a;
    hit.b    = b;
    hit.rect = sf::FloatRect({x, y}, {w, h});
    if (id) hit.id = id;
    m_hits.push_back(std::move(hit));
}

void TerminalHud::addBar(float x, float y, int cells, int fillBars, int queuedBars,
                         int lostBars, sf::Color fill, sf::Color queued, sf::Color lost) {
    BarItem bar;
    bar.rect       = sf::FloatRect({x, y}, {m_cellW * static_cast<float>(cells), m_barH});
    bar.cells      = cells;
    bar.fillBars   = fillBars;
    bar.queuedBars = queuedBars;
    bar.lostBars   = lostBars;
    bar.cFill      = fill;
    bar.cQueued    = queued;
    bar.cLost      = lost;
    m_bars.push_back(bar);
}

void TerminalHud::addSquare(float x, float y, float size, sf::Color color, bool hollow) {
    Square sq;
    sq.rect   = sf::FloatRect({x, y}, {size, size});
    sq.color  = color;
    sq.hollow = hollow;
    m_squares.push_back(sq);
}

void TerminalHud::build(const TelemetrySnapshot& snap) {
    clearLayout();
    const float cell  = m_cellW;
    const float x0    = S::MARGIN_X;
    const float lineH = S::LINE_PITCH;

    auto colX = [&](int col) { return x0 + static_cast<float>(col) * cell; };
    auto barTop = [&]() { return rowTop() + m_inkTop + (m_inkH - m_barH) * 0.5f; };

    // ── 三态按钮 [MAN][AUTO][OFF]：顺序 = EngageMode（Manual 0 / Auto 1 / Off 2）──
    auto modeButtons = [&](WeaponGroup g, int col) {
        const EngageMode cur = snap.weaponMode[weaponGroupIndex(g)];
        for (int m = 0; m < 3; ++m) {
            const auto em = static_cast<EngageMode>(m);
            const float bx = colX(col + m * S::MODE_BTN_CELLS);
            addText(std::string("[") + modeLabel(em) + "]", bx, rowTop(),
                    em == cur ? valueC() : ghostC());
            addHit(Hit::Kind::WeaponMode, static_cast<int>(g), m, bx, rowTop(),
                   static_cast<float>(S::MODE_BTN_CELLS) * cell, lineH);
        }
    };

    // ── 导弹细竖条（斜发/垂发/水平共用）：x = 左括号，cells 格 ──
    auto missileBar = [&](float x, int cells, int fillBars, int queuedBars, int lostBars,
                          const BarPaint& paint) {
        addText("[", x, rowTop(), paint.frame);
        addBar(x + cell, barTop(), cells, fillBars, queuedBars, lostBars,
               paint.fill, paint.queued, paint.lost);
        addText("]", x + cell * (1.f + static_cast<float>(cells)), rowTop(), paint.frame);
    };

    // ── ① 顶部两条全局模式 ──
    const struct { WeaponGroup g; const char* name; } globals[] = {
        {WeaponGroup::Interceptor, "INTERCEPT"},
        {WeaponGroup::AntiShip,    "ANTI-SHIP"},
    };
    for (const auto& gm : globals) {
        addText(gm.name, colX(0), rowTop(), valueC());
        modeButtons(gm.g, S::MODE_COL_GLOBAL);
        nextRow();
    }

    // ── ② 斜发：组头（组尾开关）+ 每个发射架一行 ──
    for (int g = 0; g < static_cast<int>(snap.railGroups.size()); ++g) {
        const auto& rg = snap.railGroups[static_cast<std::size_t>(g)];
        addText(std::string("斜发 ") + (rg.name ? rg.name : "--"), colX(S::COL_NAME),
                rowTop(), valueC());
        const float bx = colX(S::COL_STATUS);
        addText(rg.enabled ? "[ON]" : "[OFF]", bx, rowTop(), rg.enabled ? valueC() : ghostC());
        addHit(Hit::Kind::RailToggle, g, rg.enabled ? 1 : 0, bx, rowTop(),
               static_cast<float>(S::TOGGLE_BTN_CELLS) * cell, lineH);
        nextRow();

        int rowIdx = 0;
        for (int li = 0; li < static_cast<int>(snap.railLaunchers.size()); ++li) {
            const auto& r = snap.railLaunchers[static_cast<std::size_t>(li)];
            if (r.groupId != g) continue;
            ++rowIdx;

            const bool hot = (li < static_cast<int>(m_railFlash.size())) &&
                             m_railFlash[static_cast<std::size_t>(li)].active();
            // 架体被打爆：整行换红降档（与近防同一套语言）
            const sf::Color frame = !r.alive ? lostC() : (hot ? valueC() : labelC());
            const sf::Color body  = !r.alive ? lostC() : (hot ? valueC() : fillC());
            const sf::Color nameC = !r.alive ? lostC() : labelC();

            // 行标：字母序 A/B/C…（组内第几台，非数字编号）
            char label[8];
            std::snprintf(label, sizeof(label), "%c", static_cast<char>(
                'A' + (rowIdx - 1) % S::RACK_LABEL_LETTERS));
            addText(label, colX(S::COL_NAME), rowTop(), nameC);

            // ── 剩余满弹药架数 + 谓「架」方块 ──
            const int racks     = r.reloads;      // 剩余【满】弹药架（不含正在用的那架）
            const int rackTotal = r.reloadsMax;
            char num[16];
            std::snprintf(num, sizeof(num), "%2d", racks);
            addText(num, colX(S::COL_RACK_NUM), rowTop(), valueC());

            // 架数方块：≤4 一排、>4 两排；最多 8 个，超出按比例压缩、余量画空心
            int      squareCount   = std::clamp(racks, 0, S::MAX_RACK_SQUARES);
            bool     squarePartial = false;
            if (rackTotal > S::MAX_RACK_SQUARES) {
                const float exact = static_cast<float>(racks) *
                                    static_cast<float>(S::MAX_RACK_SQUARES) /
                                    static_cast<float>(rackTotal);
                squareCount   = std::clamp(static_cast<int>(std::floor(exact)),
                                           0, S::MAX_RACK_SQUARES);
                squarePartial = (exact - static_cast<float>(squareCount) > S::RACK_PARTIAL_EPS) &&
                                (squareCount < S::MAX_RACK_SQUARES);
            }
            {
                const int   totalSquares = squareCount + (squarePartial ? 1 : 0);
                const int   rows    = (totalSquares <= S::RACK_SLOT_CELLS) ? 1 : 2;
                const float pitch   = S::RACK_SQUARE + S::RACK_GAP;
                const float baseX   = colX(S::COL_RACK);
                const float squaresX0 = baseX + m_openInkWidth + 1.f;   // 左对齐，紧贴左括号
                const float blockH  = static_cast<float>(rows) * S::RACK_SQUARE
                                    + static_cast<float>(rows - 1) * S::RACK_GAP;
                const float topY    = barTop() + (m_barH - blockH) * 0.5f;

                // 括号只括住最宽那排（行数 > 1 时第一排就是最宽排）
                int widest = 0;
                int drawn  = 0;
                for (int row = 0; row < rows; ++row) {
                    const int inRow = std::min(S::RACK_SLOT_CELLS, totalSquares - drawn);
                    float x = squaresX0;
                    for (int k = 0; k < inRow; ++k) {
                        const bool hollow = squarePartial && (drawn + k == totalSquares - 1);
                        addSquare(x, topY + static_cast<float>(row) * pitch,
                                  S::RACK_SQUARE, body, hollow);
                        x += pitch;
                    }
                    widest = std::max(widest, inRow);
                    drawn += inRow;
                }

                if (totalSquares > 0) {
                    const float rowW = static_cast<float>(widest) * pitch - S::RACK_GAP;
                    addText("[", baseX - m_openInkLeft, rowTop(), frame);
                    addText("]", squaresX0 + rowW + 1.f - m_closeInkLeft, rowTop(), frame);
                }
            }

            // ── 弹数：放不进 2 格就用百分比（共 4 格，不压到弹药条）──
            addText(ammoReadout(r.rounds, r.capacity, 2, 4), colX(S::COL_AMMO_NUM),
                    rowTop(), valueC());

            // ── 弹药 / 装填槽：细竖条，装填按进度平推 ──
            {
                const int units = std::min(r.capacity, S::MAX_RAIL_ROUNDS);
                const int cells = barsForUnits(units);
                const int total = cells * S::MISSILE_BARS_PER_CELL;
                int filled = 0;
                if (r.reloading) {
                    filled = std::clamp(
                        static_cast<int>(std::ceil(r.reloadProgress * static_cast<float>(total))),
                        0, total);
                } else {
                    filled = fillCells(r.rounds, r.capacity, total);
                }
                missileBar(colX(S::COL_BAR), cells, filled, 0, 0,
                           {body, ghostC(), lostC(), frame});
            }

            // ── 状态词：只有 RELOAD / EMPTY（架体已毁不报状态）──
            if (r.alive) {
                if (r.reloading)       addText("RELOAD", colX(S::COL_STATUS), rowTop(), valueC());
                else if (r.rounds <= 0) addText("EMPTY", colX(S::COL_STATUS), rowTop(), alarmC());
            }
            nextRow();
        }
    }

    // ── ③ 导弹池：垂发 / 水平（细竖条，每格两根，无衬底）──
    auto poolSection = [&](const char* title,
                           const std::vector<TelemetrySnapshot::MissilePoolStatus>& pools,
                           Hit::Kind kind, std::vector<ChangeFlash>& flashes) {
        if (pools.empty()) return;
        addText(title, colX(S::COL_POOL_LABEL), rowTop(), labelC());
        nextRow();

        for (int i = 0; i < static_cast<int>(pools.size()); ++i) {
            const auto& p = pools[static_cast<std::size_t>(i)];
            const bool hot = (i < static_cast<int>(flashes.size())) &&
                             flashes[static_cast<std::size_t>(i)].active();

            // 角色 / 选中态由快照直接给出（不再逐行回头 strcmp 查弹种表）
            const bool clickable = p.asmCandidate || p.interceptorCandidate;
            const bool selected  = p.asmSelected || p.interceptorSelected;

            addText(p.name && *p.name ? p.name : "--", colX(S::COL_POOL_LABEL), rowTop(),
                    selected ? labelC() : ghostC());

            // 读数：放不进 3 格就用百分比（共 4 格，与弹药条之间仍留 0 格）
            addText(ammoReadout(p.rounds, p.capacity, 3, 4), colX(S::COL_POOL_NUM),
                    rowTop(), selected ? valueC() : labelC());

            const int cells  = barsForUnits(poolBarUnits(p.capacity));
            const int total  = cells * S::MISSILE_BARS_PER_CELL;
            const int remain = fillCells(p.rounds, p.capacity, total);
            const int q      = std::min(fillCells(p.queued, p.capacity, total), remain);
            const int red    = std::min(fillCells(p.destroyed, p.capacity, total),
                                        total - remain);

            const sf::Color frame = hot ? valueC() : (selected ? labelC() : ghostC());
            missileBar(colX(S::COL_POOL_BAR), cells, remain, q, red,
                       {hot ? valueC() : (selected ? fillC() : ghostC()),
                        hot ? valueC() : (selected ? ghostC() : surfaceC()),
                        lostC(), frame});

            if (clickable) {
                addHit(kind, p.asmCandidate ? 1 : 0, p.interceptorCandidate ? 1 : 0,
                       colX(0), rowTop(),
                       cell * static_cast<float>(S::COL_POOL_BAR + cells +
                                                 S::ROW_HIT_TAIL_CELLS),
                       lineH, p.id);
            }
            nextRow();
        }
    };
    poolSection("垂发", snap.vlsPools, Hit::Kind::VlsPool, m_vlsFlash);
    poolSection("水平", snap.horizontalPools, Hit::Kind::HorizPool, m_horizFlash);

    // ── ④ 炮弹 ASCII 条：█ 已装 + ░ 空槽 ──
    auto asciiBar = [&](float x, int rounds, int capacity, sf::Color body, sf::Color frame) {
        const int cells = S::GUN_BAR_CELLS;
        // ★ 容量未知别画成满格（旧代码默认 cells → 0/0 也画满一条）
        int filled = 0;
        if (capacity > 0) {
            const double exact = static_cast<double>(rounds) * cells /
                                 static_cast<double>(capacity);
            filled = std::clamp(static_cast<int>(std::floor(exact)), 0, cells);
        }
        addText("[", x, rowTop(), frame);
        addText(repeat(GLYPH_FULL, filled), x + cell, rowTop(), body, m_blockScale, m_blockDY);
        addText(repeat(GLYPH_GHOST, cells - filled),
                x + cell * (1.f + static_cast<float>(filled)), rowTop(), ghostC(),
                m_blockScale, m_blockDY);
        addText("]", x + cell * (1.f + static_cast<float>(cells)), rowTop(), frame);
    };

    if (!snap.mainGuns.empty()) {
        // ★ 主炮多门时只显示第一门（GunSelectSlot 作用于全部主炮），存活按该门判
        const auto& t   = snap.mainGuns.front();
        const bool  on  = t.alive;
        addText("主炮", colX(S::COL_GUN_LABEL), rowTop(), on ? valueC() : lostC());
        modeButtons(WeaponGroup::Gun, S::MODE_COL_SECTION);
        nextRow();

        for (int i = 0; i < static_cast<int>(t.slots.size()); ++i) {
            const auto& s   = t.slots[static_cast<std::size_t>(i)];
            const bool  sel = (i == t.currentSlot);
            const bool  hot = (i < static_cast<int>(m_gunFlash.size())) &&
                              m_gunFlash[static_cast<std::size_t>(i)].active();

            addText(s.name && *s.name ? s.name : "--", colX(S::COL_GUN_LABEL), rowTop(),
                    on ? (sel ? labelC() : ghostC()) : lostC());

            const int rounds = static_cast<int>(s.ammo);
            const int cap    = static_cast<int>(s.capacity);
            addText(ammoReadout(rounds, cap, 4, 5), colX(S::COL_GUN_NUM), rowTop(),
                    on ? (sel ? valueC() : labelC()) : labelC());

            asciiBar(colX(S::COL_GUN_BAR), rounds, cap,
                     on ? (hot ? valueC() : (sel ? fillC() : ghostC())) : lostC(),
                     on ? (hot ? valueC() : (sel ? labelC() : ghostC())) : lostC());
            addHit(Hit::Kind::GunRow, i, 0, colX(0), rowTop(),
                   cell * static_cast<float>(S::COL_GUN_BAR + S::GUN_BAR_CELLS +
                                             S::ROW_HIT_TAIL_CELLS),
                   lineH);
            nextRow();
        }
    }

    // ── ⑤ 近防炮：逐门一行，模式为全组一个 ──
    if (!snap.ciwsGuns.empty()) {
        addText("近防", colX(S::COL_GUN_LABEL), rowTop(), valueC());
        modeButtons(WeaponGroup::Ciws, S::MODE_COL_SECTION);
        nextRow();

        for (int i = 0; i < static_cast<int>(snap.ciwsGuns.size()); ++i) {
            const auto& t = snap.ciwsGuns[static_cast<std::size_t>(i)];
            char label[16];
            std::snprintf(label, sizeof(label), "CIWS-%d", i + 1);
            addText(label, colX(S::COL_GUN_LABEL), rowTop(), t.alive ? labelC() : lostC());

            const int rounds = t.slots.empty() ? 0 : static_cast<int>(t.slots.front().ammo);
            const int cap    = t.slots.empty() ? 0 : static_cast<int>(t.slots.front().capacity);
            addText(ammoReadout(rounds, cap, 4, 5), colX(S::COL_GUN_NUM), rowTop(),
                    t.alive ? valueC() : labelC());

            asciiBar(colX(S::COL_GUN_BAR), rounds, cap,
                     t.alive ? fillC() : lostC(),
                     t.alive ? labelC() : lostC());
            nextRow();
        }
    }

    m_height = m_y;
}

void TerminalHud::update(float dt, const TelemetrySnapshot& snap) {
    // 变化提亮：先推进计时，再重建版面（各表与快照等长、下标对齐）
    advanceFlashes(m_railFlash, snap.railLaunchers, dt,
                   [](const TelemetrySnapshot::RailAmmoStatus& r) { return r.rounds; });
    advanceFlashes(m_vlsFlash, snap.vlsPools, dt,
                   [](const TelemetrySnapshot::MissilePoolStatus& p) { return p.rounds; });
    advanceFlashes(m_horizFlash, snap.horizontalPools, dt,
                   [](const TelemetrySnapshot::MissilePoolStatus& p) { return p.rounds; });

    // 主炮亮的是"第一门"的槽（与版面一致）
    const auto& gunSlots = snap.mainGuns.empty() ? kNoGunSlots : snap.mainGuns.front().slots;
    advanceFlashes(m_gunFlash, gunSlots, dt,
                   [](const TelemetrySnapshot::SlotStatus& s) {
                       return static_cast<int>(s.ammo);
                   });

    build(snap);
}

// 导弹横条：每格 MISSILE_BARS_PER_CELL 根细竖条；可用 / 待发 / 被毁三段各自配色
void TerminalHud::appendMissileBar(const BarItem& bar, sf::Vector2f off) {
    const float cw    = m_cellW;
    const int   total = bar.cells * S::MISSILE_BARS_PER_CELL;
    const int   fillEnd     = bar.fillBars;
    const int   queuedStart = fillEnd - bar.queuedBars;
    const int   lostStart   = total - bar.lostBars;
    const float barW  = cw * S::BAR_WIDTH_RATIO;
    const float halfW = cw * S::BAR_HALF_RATIO;

    for (int i = 0; i < total; ++i) {
        sf::Color c;
        if (bar.lostBars > 0 && i >= lostStart)   c = bar.cLost;
        else if (i >= queuedStart && i < fillEnd) c = bar.cQueued;
        else if (i < fillEnd)                     c = bar.cFill;
        else continue;

        const int   cellIdx = i / S::MISSILE_BARS_PER_CELL;
        const int   half    = i % S::MISSILE_BARS_PER_CELL;
        const float x = off.x + bar.rect.position.x + static_cast<float>(cellIdx) * cw
                      + static_cast<float>(half) * halfW;
        const float y = off.y + bar.rect.position.y;
        const float h = bar.rect.size.y;

        // 一根竖条 = 两个三角（整帧所有条合成一次 draw）
        m_barVerts.append(sf::Vertex{{x, y}, c});
        m_barVerts.append(sf::Vertex{{x + barW, y}, c});
        m_barVerts.append(sf::Vertex{{x + barW, y + h}, c});
        m_barVerts.append(sf::Vertex{{x, y}, c});
        m_barVerts.append(sf::Vertex{{x + barW, y + h}, c});
        m_barVerts.append(sf::Vertex{{x, y + h}, c});
    }
}

void TerminalHud::render(sf::RenderWindow& window) {
    const sf::Vector2f off = screenOffset();

    // 竖条：全部合成一个顶点缓冲
    m_barVerts.clear();
    for (const auto& b : m_bars) appendMissileBar(b, off);
    if (m_barVerts.getVertexCount() > 0) window.draw(m_barVerts);

    // 架数方块：实心 = 整架；空心 = 非整数余量
    for (const auto& s : m_squares) {
        m_rect.setPosition({s.rect.position.x + off.x, s.rect.position.y + off.y});
        m_rect.setSize(s.rect.size);
        if (s.hollow) {
            m_rect.setFillColor(sf::Color::Transparent);
            m_rect.setOutlineThickness(1.f);
            m_rect.setOutlineColor(s.color);
        } else {
            m_rect.setFillColor(s.color);
            m_rect.setOutlineThickness(0.f);
        }
        window.draw(m_rect);
    }
    m_rect.setOutlineThickness(0.f);

    // 文本池：与 m_texts 等长；内容相同的文字不会重排字形（见 TextRender::setText）
    while (m_slots.size() < m_texts.size()) {
        m_slots.emplace_back();
        m_slots.back().setCharacterSize(S::CHAR_SIZE);
    }
    for (std::size_t i = 0; i < m_texts.size(); ++i) {
        const TextItem& t = m_texts[i];
        GlyphText&      g = m_slots[i];
        g.setText(t.text);
        g.setColor(t.color);
        if (t.scaleY != 1.f || t.dy != 0.f) {
            g.drawScaled(window, t.pos.x + off.x, t.pos.y + off.y, t.scaleY, t.dy);
        } else {
            g.setPosition({t.pos.x + off.x, t.pos.y + off.y});
            g.draw(window);
        }
    }
    // 版面变小后回收多余槽（不长期占着旧文本缓存）
    if (m_slots.size() > m_texts.size()) m_slots.resize(m_texts.size());
}

bool TerminalHud::handleEvent(const sf::Event& event, const sf::RenderWindow& window,
                              CommandQueue& out) {
    // 只关心左键按下/抬起：其他事件不换算坐标、不遍历 hitbox
    const auto* press   = event.getIf<sf::Event::MouseButtonPressed>();
    const auto* release = event.getIf<sf::Event::MouseButtonReleased>();
    if (!press && !release) return false;
    if (press && press->button != sf::Mouse::Button::Left) return false;
    if (release && release->button != sf::Mouse::Button::Left) return false;

    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    const sf::Vector2f off   = screenOffset();

    int hit = -1;
    for (int i = 0; i < static_cast<int>(m_hits.size()); ++i) {
        const Hit& h = m_hits[static_cast<std::size_t>(i)];
        if (h.rect.contains({mouse.x - off.x, mouse.y - off.y})) { hit = i; break; }
    }
    if (hit < 0) return false;

    // ★ 按下沿也消费：命中 HUD 的点击不许穿透成"开炮"（PlayingState 靠返回值挂鼠标捕获）。
    //   命令只在抬起沿发出，两态都算消费。
    if (press) return true;

    const Hit& h = m_hits[static_cast<std::size_t>(hit)];
    switch (h.kind) {
    case Hit::Kind::WeaponMode:
        out.push2(UICommandType::SetWeaponMode, h.a, h.b);
        break;
    case Hit::Kind::RailToggle:
        out.push2(UICommandType::SetRailGroupEnabled, h.a, h.b != 0 ? 0 : 1);
        break;
    case Hit::Kind::VlsPool:
    case Hit::Kind::HorizPool:
        // 一行弹种可能同时是反舰/拦截候选：点一次就把它同时点名到两个任务
        if (!h.id.empty()) {
            if (h.a) out.push(UICommandType::MissileSelectAmmo, 0, 0.f, h.id.c_str());
            if (h.b) out.push(UICommandType::InterceptorSelectAmmo, 0, 0.f, h.id.c_str());
        }
        break;
    case Hit::Kind::GunRow:
        out.push(UICommandType::GunSelectSlot, h.a);
        break;
    }
    return true;
}
