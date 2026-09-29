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
    // 每组占固定高度 GROUP_H（无论有几项），所以同一列各组的行位完全对齐。
    const float bigW = WIDTH - MODE_BTN_W - MODE_BTN_GAP;   // 大条宽（右侧让位给模式按钮）
    float colBottom[2] = {0.f, 0.f};

    for (int col = 0; col < 2; ++col) {
        const float colX = static_cast<float>(col) * (WIDTH + COL_GAP);
        float gy = 0.f;
        for (int g = 0; g < static_cast<int>(m_groups.size()); ++g) {
            const Group& grp = m_groups[g];
            if (grp.column != col) continue;

            // 组标题（左缘 = 列左缘）
            Row title;
            title.group   = g;
            title.isTitle = true;
            title.barX    = colX;
            title.nameY   = gy;
            m_rows.push_back(title);

            // 模式按钮：贴在大条右侧、与大条垂直居中
            m_btns.push_back({g, sf::FloatRect(
                {colX + bigW + MODE_BTN_GAP,
                 gy + TITLE_H + (BIG_H - MODE_BTN_H) * 0.5f},
                {MODE_BTN_W, MODE_BTN_H})});

            if (!grp.items.empty()) {
                const int n = static_cast<int>(grp.items.size());
                int big = grp.selected;
                if (big < 0 || big >= n) big = 0;

                // 大条：第一行 = 名字 + 数目/总数，第二行 = 比例%，再往下是条
                Row b;
                b.group = g; b.item = big; b.isBig = true;
                b.segmented = grp.segmented;
                b.nameY = gy + TITLE_H;
                b.barY  = gy + TITLE_H + LINE_H * 2.f;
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
                    const float sy   = gy + TITLE_H + LINE_H * 2.f + BIG_H + BIG_GAP;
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
            // 无项（CIWS）：本组只画标题 + 模式按钮，其余高度照样占位 → 下方留空。
            gy += GROUP_H + GROUP_GAP;
        }
        colBottom[col] = gy;
    }
    m_height = std::max(colBottom[0], colBottom[1]);
    if (m_height > 0.f) m_height -= GROUP_GAP;   // 去掉末尾多余的组间距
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

void AmmoSelectWidget::drawBar(sf::RenderWindow& window, float x, float y,
                               float w, float h, float ratio, sf::Color fill) {
    m_backing.setSize({w, h});
    m_backing.setPosition({m_pos.x + x, m_pos.y + y});
    m_backing.setFillColor(BAR_BACKING);
    window.draw(m_backing);

    const float fw = w * ratio;
    if (fw > 0.5f) {
        m_fill.setSize({fw, h});
        m_fill.setPosition({m_pos.x + x, m_pos.y + y});
        m_fill.setFillColor(fill);
        window.draw(m_fill);
    }
}

void AmmoSelectWidget::render(sf::RenderWindow& window) {
    for (const Row& r : m_rows) {
        if (r.isTitle) {
            TextSlot& ts = m_titleText[r.group];
            writeSlot(ts, TITLE_SIZE, TITLE_TEXT, m_groups[r.group].title.c_str(),
                      m_pos.x + r.barX, m_pos.y + r.nameY + TITLE_H * 0.5f, false);
            ts.r.draw(window);
            continue;
        }

        const Item& it = m_groups[r.group].items[r.item];
        const float ratio = fillRatio(it);

        if (r.isBig) {
            const float cy1 = m_pos.y + r.nameY + LINE_H * 0.5f;
            const float cy2 = m_pos.y + r.nameY + LINE_H * 1.5f;

            // 分段组（CIWS）：名字取组标题、数字取【合计】；非分段 = 选中项自身
            const std::vector<Item>& items = m_groups[r.group].items;
            const char* label = r.segmented ? m_groups[r.group].title.c_str() : it.name.c_str();
            float sumAmmo = it.ammo, sumCap = it.cap;
            if (r.segmented) {
                sumAmmo = 0.f; sumCap = 0.f;
                for (const Item& x : items) { sumAmmo += x.ammo; sumCap += x.cap; }
            }
            const float agg = (sumCap > 0.f) ? std::clamp(sumAmmo / sumCap, 0.f, 1.f) : 0.f;

            TextSlot& sName = m_bigName[r.group];
            writeSlot(sName, NAME_SIZE, NAME_TEXT, label, m_pos.x + r.barX, cy1, false);
            sName.r.draw(window);

            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.0f/%.0f", sumAmmo, sumCap);
            TextSlot& sNum = m_bigNum[r.group];
            writeSlot(sNum, NUM_SIZE, NUM_TEXT, buf, m_pos.x + r.barX + r.barW, cy1, true);
            sNum.r.draw(window);

            std::snprintf(buf, sizeof(buf), "%.0f%%", agg * 100.f);
            TextSlot& sPct = m_bigPct[r.group];
            writeSlot(sPct, NUM_SIZE, NUM_TEXT, buf, m_pos.x + r.barX + r.barW, cy2, true);
            sPct.r.draw(window);

            if (r.segmented && !items.empty()) {
                // 段宽 = (条宽 − 段间空隙) / 段数；每段各自衬底 ⇒ 空隙处直接露底，一眼看分了几门
                const int   n    = static_cast<int>(items.size());
                const float gap  = SEG_GAP;
                float segW = (r.barW - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
                if (segW < 0.f) segW = 0.f;
                for (int i = 0; i < n; ++i)
                    drawBar(window, r.barX + static_cast<float>(i) * (segW + gap), r.barY,
                            segW, r.barH, fillRatio(items[static_cast<size_t>(i)]), BAR_FILL_BIG);
            } else {
                drawBar(window, r.barX, r.barY, r.barW, r.barH, ratio, BAR_FILL_BIG);
            }
        } else {
            const bool hovered = (r.slot >= 0 && r.slot == m_hover);
            TextSlot& s = m_smallName[r.group][r.item];
            writeSlot(s, NAME_SIZE, hovered ? NAME_HOVER : NAME_TEXT, it.name.c_str(),
                      m_pos.x + r.barX, m_pos.y + r.nameY + LINE_H * 0.5f, false);
            s.r.draw(window);
            drawBar(window, r.barX, r.barY, r.barW, r.barH, ratio, BAR_FILL);
        }
    }

    // 模式按钮：无边框；背景 = 状态色低 alpha，文字 = 状态色实色。
    for (int i = 0; i < static_cast<int>(m_btns.size()); ++i) {
        const ModeBtn& b = m_btns[i];
        const int   mode = groupMode(b.group);
        const sf::Color c = MODE_COLOR[mode];
        const std::uint8_t a = (i == m_hoverBtn) ? MODE_BG_ALPHA_HOVER : MODE_BG_ALPHA;

        m_backing.setSize(b.rect.size);
        m_backing.setPosition({m_pos.x + b.rect.position.x, m_pos.y + b.rect.position.y});
        m_backing.setFillColor(sf::Color(c.r, c.g, c.b, a));
        window.draw(m_backing);

        TextSlot& t = m_btnText[b.group];
        writeSlotCentered(t, MODE_SIZE, c, MODE_LABEL[mode],
                          m_pos.x + b.rect.position.x + b.rect.size.x * 0.5f,
                          m_pos.y + b.rect.position.y + b.rect.size.y * 0.5f);
        t.r.draw(window);
    }
}

// ── 交互 ──

int AmmoSelectWidget::slotAt(const sf::Vector2f& mouse) const {
    const sf::Vector2f local = mouse - m_pos;   // 命中区存在组件坐标
    for (int i = 0; i < static_cast<int>(m_slots.size()); ++i)
        if (m_slots[i].rect.contains(local)) return i;
    return -1;
}

int AmmoSelectWidget::btnAt(const sf::Vector2f& mouse) const {
    const sf::Vector2f local = mouse - m_pos;
    for (int i = 0; i < static_cast<int>(m_btns.size()); ++i)
        if (m_btns[i].rect.contains(local)) return i;
    return -1;
}

std::optional<AmmoSelectWidget::Pick>
AmmoSelectWidget::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const sf::Vector2f mouse(static_cast<float>(mp.x), static_cast<float>(mp.y));

    if (event.is<sf::Event::MouseMoved>()) {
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
