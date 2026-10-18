#include "AmmoSelectWidget.h"
#include "layout/DefaultLayout.h"
#include <algorithm>
#include <cstdio>

using namespace AmmoSelectLayout;

namespace {
// 条填充比 = 余量 / 容量，clamp 到 [0,1]（容量 <= 0 → 0）
float fillRatio(const AmmoSelectWidget::Item& it) {
    if (it.cap <= 0.f) return 0.f;
    return std::clamp(it.ammo / it.cap, 0.f, 1.f);
}
}  // namespace

// ── 数据 ──

void AmmoSelectWidget::setData(std::vector<Group> groups) {
    // ── 数值变化高亮：ammo 与上一帧不同 → 该 (组,项) 高亮 FLASH_SECONDS 秒 ──
    const float now = m_clock.getElapsedTime().asSeconds();
    m_flashUntil.resize(groups.size());
    for (size_t g = 0; g < groups.size(); ++g) {
        std::vector<float>& fu = m_flashUntil[g];
        const std::vector<Item>& items = groups[g].items;
        if (fu.size() != items.size()) fu.assign(items.size(), 0.f);   // 首次/项数变 → 不触发
        if (g >= m_groups.size() || m_groups[g].items.size() != items.size()) continue;
        for (size_t i = 0; i < items.size(); ++i)
            if (m_groups[g].items[i].ammo != items[i].ammo) fu[i] = now + FLASH_SECONDS;
    }

    m_groups = std::move(groups);
    m_width  = WIDTH * 2.f + COL_GAP;
    m_hover  = -1;
    m_hoverBtn = -1;
    layout();
}

void AmmoSelectWidget::setPosition(const sf::Vector2f& pos) { m_pos = pos; }

int AmmoSelectWidget::groupMode(int group) const {
    if (group < 0 || group >= static_cast<int>(m_groups.size())) return 1;
    const int m = m_groups[group].mode;
    return (m >= 0 && m < 3) ? m : 1;
}

const AmmoSelectWidget::Item* AmmoSelectWidget::itemAt(int group, int item) const {
    if (group < 0 || group >= static_cast<int>(m_groups.size())) return nullptr;
    const std::vector<Item>& items = m_groups[group].items;
    if (item < 0 || item >= static_cast<int>(items.size())) return nullptr;
    return &items[item];
}

// ── 布局（组件坐标：左上角 = 原点；setPosition 时整体平移）──

void AmmoSelectWidget::layout() {
    m_rows.clear();
    m_slots.clear();
    m_btns.clear();

    // 文字槽按数据量增长（只增不减）：槽数在装配期确定、战斗中不变 ⇒ 下标稳定。
    const int ng = static_cast<int>(m_groups.size());
    growSlots(m_titleText, ng);
    growSlots(m_bigName,   ng);
    growSlots(m_bigNum,    ng);
    growSlots(m_bigPct,    ng);
    growSlots(m_btnText,   ng);
    if (static_cast<int>(m_smallName.size()) < ng)
        m_smallName.resize(static_cast<size_t>(ng));
    for (int g = 0; g < ng; ++g) {
        const int ni = static_cast<int>(m_groups[static_cast<size_t>(g)].items.size());
        if (static_cast<int>(m_smallName[static_cast<size_t>(g)].size()) < ni)
            m_smallName[static_cast<size_t>(g)].resize(static_cast<size_t>(ni));
    }

    // 两列【独立】堆叠：列 0 在左、列 1 在右；列内组序 = m_groups 里 column 匹配的顺序。
    const float bigW = WIDTH - MODE_BTN_W - MODE_BTN_GAP;   // 大条宽（右侧让位给模式按钮）

    // ── 各列内容总高（折叠组矮、展开组高）──
    float colH[2] = {0.f, 0.f};
    for (int col = 0; col < 2; ++col) {
        const float gh = m_colExpanded[col] ? GROUP_H : GROUP_H_COLLAPSED;
        float h = 0.f;
        for (int g = 0; g < static_cast<int>(m_groups.size()); ++g)
            if (m_groups[static_cast<size_t>(g)].column == col) h += gh + GROUP_GAP;
        colH[col] = (h > 0.f) ? (h - GROUP_GAP) : 0.f;   // 去掉末尾多余的组间距
    }
    m_height = std::max(colH[0], colH[1]);

    // ★ 列内【底对齐】：本列内容自底向上生长 ⇒ 另一列未展开时，其内容仍留在底部。
    for (int col = 0; col < 2; ++col) {
        const float colX = static_cast<float>(col) * (WIDTH + COL_GAP);
        const bool  exp  = m_colExpanded[col];
        float gy = m_height - colH[col];
        for (int g = 0; g < static_cast<int>(m_groups.size()); ++g) {
            const Group& grp = m_groups[static_cast<size_t>(g)];
            if (grp.column != col) continue;

            const int n = static_cast<int>(grp.items.size());
            int big = grp.selected;
            if (big < 0 || big >= n) big = 0;

            if (!exp) {
                // ── 折叠态：头行(模块类型 + 当前弹种) + 当前备弹条 + 模式按钮 ──
                if (n > 0) {
                    Row b;
                    b.group = g; b.item = big; b.isBig = true; b.collapsed = true;
                    b.segmented = grp.segmented;
                    b.nameY = gy;                    // 头行
                    b.barY  = gy + TITLE_H;
                    b.barH  = BIG_H;
                    b.barX  = colX;
                    b.barW  = bigW;                  // 右侧让位给模式按钮
                    m_rows.push_back(b);
                }
                m_btns.push_back({g, sf::FloatRect(
                    {colX + bigW + MODE_BTN_GAP,
                     gy + TITLE_H + (BIG_H - MODE_BTN_H) * 0.5f},
                    {MODE_BTN_W, MODE_BTN_H})});
                gy += GROUP_H_COLLAPSED + GROUP_GAP;
                continue;
            }

            // ── 展开态：头行(模块类型+当前弹种+数目/总数) / 百分比 / 条 / 小条行 / 模式按钮 ──
            if (n > 0) {
                Row b;
                b.group = g; b.item = big; b.isBig = true;
                b.segmented = grp.segmented;
                b.nameY = gy;                        // 头行
                b.barY  = gy + TITLE_H + LINE_H;
                b.barH  = BIG_H;
                b.barX  = colX;
                b.barW  = bigW;
                m_rows.push_back(b);

                // 小条：并排一行、左对齐，hitbox 之间无空隙。
                // hitbox 宽 = min(列宽 / 小条数, 列宽 × 上限)；条宽 = hitbox 宽 × (1 − 安全余量)。
                // 分段组（CIWS）：所有项都进了大条 → 不画小条行。
                const int smallCount = grp.segmented ? 0 : n - 1;
                if (smallCount > 0) {
                    const float hitW = std::min(WIDTH / static_cast<float>(smallCount),
                                                WIDTH * SMALL_MAX_W_RATIO);
                    const float barW = hitW * (1.f - SMALL_SAFE_RATIO);
                    const float sy   = gy + TITLE_H + LINE_H + BIG_H + BIG_GAP;
                    int sc = 0;
                    for (int i = 0; i < n; ++i) {
                        if (i == big) continue;
                        const float cx = colX + static_cast<float>(sc) * hitW;  // hitbox 左缘（紧邻上一个）
                        Row r;
                        r.group = g;
                        r.item  = i;
                        r.slot  = static_cast<int>(m_slots.size());
                        r.nameY = sy;
                        r.barY  = sy + LINE_H;
                        r.barH  = SMALL_H;
                        r.barX  = cx;
                        r.barW  = barW;
                        m_rows.push_back(r);
                        m_slots.push_back({g, i, sf::FloatRect({cx, sy}, {hitW, LINE_H + SMALL_H})});
                        ++sc;
                    }
                }
            }
            // 无项（CIWS）：本组只画头行 + 模式按钮，其余高度照样占位 → 下方留空。
            m_btns.push_back({g, sf::FloatRect(
                {colX + bigW + MODE_BTN_GAP,
                 gy + TITLE_H + LINE_H + (BIG_H - MODE_BTN_H) * 0.5f},
                {MODE_BTN_W, MODE_BTN_H})});
            gy += GROUP_H + GROUP_GAP;
        }
    }
}

// ── 绘制 ──

void AmmoSelectWidget::growSlots(std::vector<TextSlot>& v, int n) {
    if (n > 0 && static_cast<int>(v.size()) < n) v.resize(static_cast<size_t>(n));
}

void AmmoSelectWidget::writeSlot(TextSlot& s, unsigned size, sf::Color color,
                                 const char* str, float x, float cy, bool rightAlign) {
    if (s.last != str || s.size != size || s.color != color) {
        s.r.setText(str);                  // const char* 重载：不额外构 std::string
        s.r.setCharacterSize(size);
        s.r.setColor(color);
        s.last  = str;
        s.size  = size;
        s.color = color;
    }
    // 位置每帧重算（局部坐标 + m_pos 会随窗口/布局变）；空/未变时 getLocalBounds 命中缓存，不重排。
    const float tw = s.r.getLocalBounds().size.x;
    s.r.setLeftCentered({rightAlign ? (x - tw) : x, cy});
}

void AmmoSelectWidget::writeSlotCentered(TextSlot& s, unsigned size, sf::Color color,
                                         const char* str, float cx, float cy) {
    if (s.last != str || s.size != size || s.color != color) {
        s.r.setText(str);
        s.r.setCharacterSize(size);
        s.r.setColor(color);
        s.last  = str;
        s.size  = size;
        s.color = color;
    }
    s.r.setCentered({cx, cy});
}

void AmmoSelectWidget::drawBar(sf::RenderWindow& window, float ax, float ay,
                               float w, float h, float ratio, sf::Color fill, sf::Color backing) {
    // ★ 填充段与衬底段【互斥】：各占各的宽度，不再"衬底整宽 + 填充叠上去"，
    //   否则半透明填充会被衬底垫亮，alpha 档位就不等于观感。
    const float fw = w * ratio;      // 填充段宽
    const float bw = w - fw;         // 衬底段宽（未填充部分）

    if (fw > 0.5f) {
        m_fill.setSize({fw, h});
        m_fill.setPosition({ax, ay});
        m_fill.setFillColor(fill);
        window.draw(m_fill);
    }
    if (bw > 0.5f) {
        m_backing.setSize({bw, h});
        m_backing.setPosition({ax + fw, ay});
        m_backing.setFillColor(backing);
        window.draw(m_backing);
    }

    // ── 两端堵头 + 当前位置封口 ──
    //   ★ 与竖滑条同一套刻度语言：两端 = 条厚 × 1.5，当前值 = 条厚 × 1.2，
    //     中心压在条的上/下边缘之外，颜色取【当前条色】⇒ 常态/闪烁/失能都自动跟。
    const float sideLen = h * BAR_CAP_SIDE;
    const float midLen  = h * BAR_CAP_VALUE;
    const float sideY   = ay - (sideLen - h) * 0.5f;
    const float midY    = ay - (midLen - h) * 0.5f;

    m_mark.setFillColor(fill);
    m_mark.setSize({BAR_CAP_W, sideLen});
    m_mark.setPosition({ax - BAR_CAP_W * 0.5f, sideY});
    window.draw(m_mark);
    m_mark.setPosition({ax + w - BAR_CAP_W * 0.5f, sideY});
    window.draw(m_mark);

    m_mark.setSize({BAR_CAP_W, midLen});
    m_mark.setPosition({ax + fw - BAR_CAP_W * 0.5f, midY});
    window.draw(m_mark);
}

void AmmoSelectWidget::render(sf::RenderWindow& window) {
    const float top = m_pos.y - m_height;   // ★ m_pos = 【左下角】 ⇒ 换算成顶部

    // 数值变化高亮：FLASH_SECONDS 内该 (组,项) 用强调色
    const float now = m_clock.getElapsedTime().asSeconds();
    auto flashing = [&](int g, int i) {
        return g >= 0 && g < static_cast<int>(m_flashUntil.size())
            && i >= 0 && i < static_cast<int>(m_flashUntil[static_cast<size_t>(g)].size())
            && now < m_flashUntil[static_cast<size_t>(g)][static_cast<size_t>(i)];
    };

    // 分段大条（CIWS）：逐段各自衬底，空隙直接露底 → 一眼看分了几门
    auto drawSegs = [&](const Row& r, float ax, float ay) {
        const std::vector<Item>& items = m_groups[r.group].items;
        const int   n    = static_cast<int>(items.size());
        const float gap  = SEG_GAP;
        float segW = (r.barW - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
        if (segW < 0.f) segW = 0.f;
        for (int i = 0; i < n; ++i)
            drawBar(window, ax + static_cast<float>(i) * (segW + gap), ay,
                    segW, r.barH, fillRatio(items[static_cast<size_t>(i)]),
                    items[static_cast<size_t>(i)].dead
                        ? DEAD_FG
                        : (flashing(r.group, i) ? FLASH_COLOR : BAR_FILL_BIG),
                    items[static_cast<size_t>(i)].dead ? BAR_BACKING_DEAD : BAR_BACKING);
    };

    for (const Row& r : m_rows) {
        const Item& it = m_groups[r.group].items[r.item];
        const float ratio = fillRatio(it);

        if (r.isBig) {
            const std::vector<Item>& items = m_groups[r.group].items;
            const float cyHdr = top + r.nameY + TITLE_H * 0.5f;   // 头行中线
            // 头行高亮 / 失能：分段组看任一段，普通组看选中项（与"条"同一口径）
            bool fl   = flashing(r.group, r.item);
            bool dead = it.dead;
            if (r.segmented)
                for (int i = 0; i < static_cast<int>(items.size()); ++i) {
                    fl   = fl   || flashing(r.group, i);
                    dead = dead || items[static_cast<size_t>(i)].dead;
                }

            // ── 头行左半：【模块类型】+【当前弹种】= 两个独立 TextRender、固定 x 槽（上下对齐）──
            TextSlot& sTitle = m_titleText[r.group];
            writeSlot(sTitle, TITLE_SIZE, dead ? DEAD_FG : (fl ? FLASH_COLOR : TITLE_TEXT),
                      m_groups[r.group].title.c_str(), m_pos.x + r.barX, cyHdr, false);
            sTitle.r.draw(window);
            if (!r.segmented) {   // 分段组(CIWS)无独立弹种 → 头行只写类型
                TextSlot& sName = m_bigName[r.group];
                writeSlot(sName, NAME_SIZE, it.dead ? DEAD_FG : (fl ? FLASH_COLOR : NAME_TEXT),
                          it.name.c_str(), m_pos.x + r.barX + HDR_TYPE_W, cyHdr, false);
                sName.r.draw(window);
            }

            // ── 折叠态：头行 + 条 ──
            if (r.collapsed) {
                if (r.segmented && !items.empty())
                    drawSegs(r, m_pos.x + r.barX, top + r.barY);
                else
                    drawBar(window, m_pos.x + r.barX, top + r.barY, r.barW, r.barH, ratio,
                            it.dead ? DEAD_FG : (fl ? FLASH_COLOR : BAR_FILL_BIG),
                            it.dead ? BAR_BACKING_DEAD : BAR_BACKING);
                continue;
            }

            // ── 展开态：头行右侧 = 数目/总数；下一行右侧 = 百分比 ──
            // 数字取【合计】（分段组）或选中项自身
            float sumAmmo = it.ammo, sumCap = it.cap;
            if (r.segmented) {
                sumAmmo = 0.f; sumCap = 0.f;
                for (const Item& x : items) { sumAmmo += x.ammo; sumCap += x.cap; }
            }
            const float agg = (sumCap > 0.f) ? std::clamp(sumAmmo / sumCap, 0.f, 1.f) : 0.f;

            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.0f/%.0f", sumAmmo, sumCap);
            TextSlot& sNum = m_bigNum[r.group];
            writeSlot(sNum, NUM_SIZE, it.dead ? DEAD_FG : (fl ? FLASH_COLOR : NUM_TEXT), buf,
                      m_pos.x + r.barX + r.barW, cyHdr, true);
            sNum.r.draw(window);

            std::snprintf(buf, sizeof(buf), "%.0f%%", agg * 100.f);
            TextSlot& sPct = m_bigPct[r.group];
            writeSlot(sPct, NUM_SIZE, it.dead ? DEAD_FG : (fl ? FLASH_COLOR : NUM_TEXT), buf,
                      m_pos.x + r.barX + r.barW,
                      top + r.nameY + TITLE_H + LINE_H * 0.5f, true);
            sPct.r.draw(window);

            if (r.segmented && !items.empty())
                drawSegs(r, m_pos.x + r.barX, top + r.barY);
            else
                drawBar(window, m_pos.x + r.barX, top + r.barY, r.barW, r.barH, ratio,
                        it.dead ? DEAD_FG : (fl ? FLASH_COLOR : BAR_FILL_BIG),
                        it.dead ? BAR_BACKING_DEAD : BAR_BACKING);
        } else {
            const bool hovered = (r.slot >= 0 && r.slot == m_hover);
            const bool fl = flashing(r.group, r.item);
            TextSlot& s = m_smallName[r.group][r.item];
            writeSlot(s, NAME_SIZE,
                      it.dead ? DEAD_FG
                              : (hovered ? NAME_HOVER : (fl ? FLASH_COLOR : NAME_TEXT)),
                      it.name.c_str(), m_pos.x + r.barX, top + r.nameY + LINE_H * 0.5f, false);
            s.r.draw(window);
            drawBar(window, m_pos.x + r.barX, top + r.barY, r.barW, r.barH, ratio,
                    it.dead ? DEAD_FG : (fl ? FLASH_COLOR : BAR_FILL),
                    it.dead ? BAR_BACKING_DEAD : BAR_BACKING);
        }
    }

    // 模式按钮（仅展开态存在）：无边框；背景 = 状态色低 alpha，文字 = 状态色实色。
    for (int i = 0; i < static_cast<int>(m_btns.size()); ++i) {
        const ModeBtn& b = m_btns[i];
        const int   mode = groupMode(b.group);
        const sf::Color c = MODE_COLOR[mode];
        const std::uint8_t a = (i == m_hoverBtn) ? MODE_BG_ALPHA_HOVER : MODE_BG_ALPHA;

        m_backing.setSize(b.rect.size);
        m_backing.setPosition({m_pos.x + b.rect.position.x, top + b.rect.position.y});
        m_backing.setFillColor(sf::Color(c.r, c.g, c.b, a));
        window.draw(m_backing);

        TextSlot& t = m_btnText[b.group];
        writeSlotCentered(t, MODE_SIZE, c, MODE_LABEL[mode],
                          m_pos.x + b.rect.position.x + b.rect.size.x * 0.5f,
                          top + b.rect.position.y + b.rect.size.y * 0.5f);
        t.r.draw(window);
    }
}

// ── 交互 ──

int AmmoSelectWidget::slotAt(const sf::Vector2f& mouse) const {
    const sf::Vector2f local(mouse.x - m_pos.x, mouse.y - (m_pos.y - m_height));  // 命中区存于【顶部】坐标系
    for (int i = 0; i < static_cast<int>(m_slots.size()); ++i)
        if (m_slots[i].rect.contains(local)) return i;
    return -1;
}

int AmmoSelectWidget::btnAt(const sf::Vector2f& mouse) const {
    const sf::Vector2f local(mouse.x - m_pos.x, mouse.y - (m_pos.y - m_height));
    for (int i = 0; i < static_cast<int>(m_btns.size()); ++i)
        if (m_btns[i].rect.contains(local)) return i;
    return -1;
}

// 鼠标是否在某列上（列矩形 = 整列竖向范围；用【当前高度】⇒ 展开后向上移动仍算在列内）
int AmmoSelectWidget::colAt(const sf::Vector2f& mouse) const {
    const float lx = mouse.x - m_pos.x;
    const float ly = mouse.y - (m_pos.y - m_height);
    if (ly < 0.f || ly > m_height) return -1;
    for (int col = 0; col < 2; ++col) {
        const float x0 = static_cast<float>(col) * (WIDTH + COL_GAP);
        if (lx >= x0 && lx <= x0 + WIDTH) return col;
    }
    return -1;
}

std::optional<AmmoSelectWidget::Pick>
AmmoSelectWidget::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const sf::Vector2f mouse(static_cast<float>(mp.x), static_cast<float>(mp.y));

    if (event.is<sf::Event::MouseMoved>()) {
        // ★ 悬停哪一列 → 哪一列展开（两列独立）；展开/收起改变行位 ⇒ 立即重排，
        //   否则同帧的点击会命中旧布局的 hitbox。
        const int col = colAt(mouse);
        bool changed = false;
        for (int c = 0; c < 2; ++c) {
            const bool on = (c == col);
            if (m_colExpanded[c] != on) { m_colExpanded[c] = on; changed = true; }
        }
        if (changed) layout();
        m_hover    = slotAt(mouse);
        m_hoverBtn = btnAt(mouse);
        return std::nullopt;
    }
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) {
            if (const int b = btnAt(mouse); b >= 0)
                return Pick{Pick::Kind::ModeButton, m_btns[b].group, -1};
            if (const int s = slotAt(mouse); s >= 0)
                return Pick{Pick::Kind::Item, m_slots[s].group, m_slots[s].item};
        }
    }
    return std::nullopt;
}
