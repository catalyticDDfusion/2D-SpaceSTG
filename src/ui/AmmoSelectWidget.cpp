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
    m_width  = WIDTH;
    m_hover  = -1;
    layout();
}

void AmmoSelectWidget::setPosition(const sf::Vector2f& pos) { m_pos = pos; }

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

    float y = 0.f;
    for (int g = 0; g < static_cast<int>(m_groups.size()); ++g) {
        const Group& grp = m_groups[g];

        // 组标题
        Row title;
        title.group   = g;
        title.isTitle = true;
        title.nameY   = y;
        m_rows.push_back(title);
        y += TITLE_H;

        if (!grp.items.empty()) {
            const int n = static_cast<int>(grp.items.size());
            int big = grp.selected;
            if (big < 0 || big >= n) big = 0;

            // 大条：第一行 = 名字 + 数目/总数，第二行 = 比例%，再往下是条
            Row b;
            b.group = g; b.item = big; b.isBig = true;
            b.nameY = y;
            b.barY  = y + LINE_H * 2.f;
            b.barH  = BIG_H;
            b.barX  = 0.f;
            b.barW  = m_width;
            m_rows.push_back(b);
            y = b.barY + BIG_H + BIG_GAP;

            // 小条：并排一行、左对齐，hitbox 之间无空隙。
            // hitbox 宽 = min(组件宽 / 小条数, 组件宽 × 上限)；条宽 = hitbox 宽 × (1 − 安全余量)。
            const int smallCount = n - 1;
            if (smallCount > 0) {
                const float hitW = std::min(m_width / static_cast<float>(smallCount),
                                            m_width * SMALL_MAX_W_RATIO);
                const float barW = hitW * (1.f - SMALL_SAFE_RATIO);
                int col = 0;
                for (int i = 0; i < n; ++i) {
                    if (i == big) continue;
                    const float cx = static_cast<float>(col) * hitW;   // hitbox 左缘（紧邻上一个）
                    Row r;
                    r.group = g;
                    r.item  = i;
                    r.slot  = static_cast<int>(m_slots.size());
                    r.nameY = y;
                    r.barY  = y + LINE_H;
                    r.barH  = SMALL_H;
                    r.barX  = cx;
                    r.barW  = barW;
                    m_rows.push_back(r);
                    m_slots.push_back({g, i, sf::FloatRect({cx, y}, {hitW, LINE_H + SMALL_H})});
                    ++col;
                }
                y += LINE_H + SMALL_H + SMALL_GAP;
            }
            // 无小条时不额外加：BIG_GAP 已在上面加过
        }
        y += GROUP_GAP;
    }
    m_height = (y > 0.f) ? (y - GROUP_GAP) : 0.f;   // 去掉末尾多余的组间距
}

// ── 绘制 ──

void AmmoSelectWidget::drawText(sf::RenderWindow& window, const std::string& s,
                                unsigned size, sf::Color color,
                                float x, float cy, bool rightAlign) {
    m_text.setText(s);
    m_text.setCharacterSize(size);
    m_text.setColor(color);
    // 右对齐：左缘 = 目标右缘 − 文本宽；左对齐：左缘 = x。垂直一律按行中心对齐。
    const float tw = m_text.getLocalBounds().size.x;
    m_text.setLeftCentered({rightAlign ? (x - tw) : x, cy});
    m_text.draw(window);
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
            drawText(window, m_groups[r.group].title, TITLE_SIZE, TITLE_TEXT,
                     m_pos.x, m_pos.y + r.nameY + TITLE_H * 0.5f, false);
            continue;
        }

        const Item& it = m_groups[r.group].items[r.item];

        if (r.isBig) {
            const float cy1 = m_pos.y + r.nameY + LINE_H * 0.5f;
            const float cy2 = m_pos.y + r.nameY + LINE_H * 1.5f;
            drawText(window, it.name, NAME_SIZE, NAME_TEXT, m_pos.x, cy1, false);

            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.0f/%.0f", it.ammo, it.cap);
            drawText(window, buf, NUM_SIZE, NUM_TEXT, m_pos.x + m_width, cy1, true);

            std::snprintf(buf, sizeof(buf), "%.0f%%", fillRatio(it) * 100.f);
            drawText(window, buf, NUM_SIZE, NUM_TEXT, m_pos.x + m_width, cy2, true);

            drawBar(window, r.barX, r.barY, r.barW, r.barH, fillRatio(it), BAR_FILL_BIG);
        } else {
            const bool hovered = (r.slot >= 0 && r.slot == m_hover);
            drawText(window, it.name, NAME_SIZE,
                     hovered ? NAME_HOVER : NAME_TEXT,
                     m_pos.x + r.barX, m_pos.y + r.nameY + LINE_H * 0.5f, false);
            drawBar(window, r.barX, r.barY, r.barW, r.barH, fillRatio(it), BAR_FILL);
        }
    }
}

// ── 交互 ──

int AmmoSelectWidget::slotAt(const sf::Vector2f& mouse) const {
    for (int i = 0; i < static_cast<int>(m_slots.size()); ++i) {
        const sf::FloatRect& rc = m_slots[i].rect;
        const sf::FloatRect world({m_pos.x + rc.position.x, m_pos.y + rc.position.y},
                                  rc.size);
        if (world.contains(mouse)) return i;
    }
    return -1;
}

std::optional<AmmoSelectWidget::Pick>
AmmoSelectWidget::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const sf::Vector2f mouse(static_cast<float>(mp.x), static_cast<float>(mp.y));

    if (event.is<sf::Event::MouseMoved>()) {
        m_hover = slotAt(mouse);
        return std::nullopt;
    }
    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) {
            const int s = slotAt(mouse);
            if (s >= 0) return Pick{m_slots[s].group, m_slots[s].item};
        }
    }
    return std::nullopt;
}
