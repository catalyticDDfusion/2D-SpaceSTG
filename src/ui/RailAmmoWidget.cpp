#include "RailAmmoWidget.h"
#include "UiTheme.h"
#include "../core/Palette.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

// ── 视觉口径（屏幕像素）──
constexpr float kTargetPx   = 150.f; // 单块最长边目标尺寸
constexpr float kGapPx      = 2.f;   // 方格间隔
constexpr float kBasePadPx  = 2.f;   // 基底内边距（格间隙同宽）
constexpr float kStripGapPx = 2.f;   // 基底与底部分段条的间距
constexpr float kStripHPx   = 4.5f;  // 底部分段条高度
constexpr float kStripSegGapPx = 2.f; // 分段条内部间隔
constexpr float kPairGapPx  = 12.f;  // 对称对两块之间的间距
constexpr float kOutlinePx  = 2.f;   // 基底轮廓线宽（与内部间隔同宽）

constexpr unsigned kTextSize   = 18;  // 上方/下方文字
constexpr float    kTextGapPx  = 12.f; // 模块名与整组右缘的间距
constexpr float    kTextLineH  = 24.f;
constexpr unsigned kTextAlpha  = 96;  // 低 alpha

const sf::Color kBaseColor   = Palette::alpha(Palette::DARK_BASE, 235);
const sf::Color kEmptyColor  = Palette::alpha(Palette::BTN_IDLE, 255);
const sf::Color kLoadedColor = Palette::alpha(Palette::INSTRUMENT, Palette::A_EMPH);
const sf::Color kBorderColor = Palette::alpha(Palette::INSTRUMENT, Palette::A_LABEL);
const sf::Color kReloadBar   = Palette::alpha(Palette::INSTRUMENT, 70);
const sf::Color kStripOn     = Palette::alpha(Palette::INSTRUMENT, Palette::A_EMPH);
const sf::Color kStripUsed   = Palette::GRAY;

}  // namespace

RailAmmoWidget::RailAmmoWidget() {
    for (int i = 0; i < 2; ++i) {
        m_topText[i].setCharacterSize(kTextSize);
        m_topText[i].setColor(UiTheme::paper(static_cast<std::uint8_t>(kTextAlpha)));
        m_bottomText[i].setCharacterSize(kTextSize);
        m_bottomText[i].setColor(UiTheme::paper(static_cast<std::uint8_t>(kTextAlpha)));
    }
    m_nameText.setCharacterSize(kTextSize);
    m_nameText.setColor(UiTheme::paper(static_cast<std::uint8_t>(kTextAlpha)));
}

void RailAmmoWidget::setData(const TelemetrySnapshot::RailAmmoStatus& a,
                             const TelemetrySnapshot::RailAmmoStatus* b,
                             const char* moduleName) {
    m_items[0] = a;
    m_count = 1;
    if (b) {
        m_items[1] = *b;
        m_count = 2;
    }
    m_moduleName = moduleName ? moduleName : "";

    m_cols = std::max(1, a.tubesAcross);
    m_rows = std::max(1, a.rows);
    m_visible = (a.capacity > 0 && a.tubesAcross > 0 && a.rows > 0);
    rebuildLayout();
}

void RailAmmoWidget::clear() {
    m_count = 0;
    m_visible = false;
}

void RailAmmoWidget::rebuildLayout() {
    if (m_count <= 0) {
        m_totalW = 0.f;
        m_totalH = 0.f;
        return;
    }

    const int n = std::max(m_cols, m_rows);
    const float inner = kTargetPx - 2.f * kBasePadPx - static_cast<float>(n - 1) * kGapPx;
    const int cell = static_cast<int>(std::floor(inner / static_cast<float>(n)));
    m_cellPx = static_cast<unsigned>(std::max(1, cell));

    m_gridW = static_cast<float>(m_cols * static_cast<int>(m_cellPx)) +
              static_cast<float>(m_cols - 1) * kGapPx;
    m_gridH = static_cast<float>(m_rows * static_cast<int>(m_cellPx)) +
              static_cast<float>(m_rows - 1) * kGapPx;
    m_baseW = m_gridW + 2.f * kBasePadPx;
    m_baseH = m_gridH + 2.f * kBasePadPx;

    m_stripBlock = (m_items[0].reloadsMax > 0)
        ? (kStripGapPx + kStripHPx) : 0.f;
    m_totalW = m_baseW * static_cast<float>(m_count) +
               static_cast<float>(m_count - 1) * kPairGapPx;
    m_totalH = kTextLineH + m_baseH + m_stripBlock + kTextLineH;

    // 抽取顺序：两轮互补；每行起点按行号在 0/1 之间交替，行内隔一列。
    const int total = m_cols * m_rows;
    m_rank.assign(static_cast<size_t>(total), 0);
    int k = 0;
    for (int round = 0; round < 2; ++round) {
        for (int r = 0; r < m_rows; ++r) {
            const int start = (r + round) & 1;
            for (int c = start; c < m_cols; c += 2) {
                if (k < total) m_rank[static_cast<size_t>(r * m_cols + c)] = k++;
            }
        }
    }
}

void RailAmmoWidget::render(sf::RenderWindow& window) {
    if (!m_visible) return;

    const int total = m_cols * m_rows;
    const float gridY = m_pos.y + kTextLineH;

    for (int i = 0; i < m_count; ++i) {
        const auto& d = m_items[i];
        const float gx = m_pos.x + static_cast<float>(i) * (m_baseW + kPairGapPx);

        // 基底
        sf::RectangleShape base({m_baseW, m_baseH});
        base.setPosition({gx, gridY});
        base.setFillColor(kBaseColor);
        base.setOutlineThickness(kOutlinePx);
        base.setOutlineColor(kBorderColor);
        window.draw(base);

        // 方格：按抽取顺序把已打掉的格子变深色。
        const int fired = d.alive
            ? std::clamp(d.capacity - d.rounds, 0, total)
            : total;

        for (int r = 0; r < m_rows; ++r) {
            for (int c = 0; c < m_cols; ++c) {
                const int idx = r * m_cols + c;
                sf::RectangleShape cell(
                    {static_cast<float>(m_cellPx), static_cast<float>(m_cellPx)});
                cell.setPosition(
                    {gx + kBasePadPx +
                         static_cast<float>(c) * (static_cast<float>(m_cellPx) + kGapPx),
                     gridY + kBasePadPx +
                         static_cast<float>(r) * (static_cast<float>(m_cellPx) + kGapPx)});
                const bool empty = (static_cast<size_t>(idx) < m_rank.size()) &&
                                   (m_rank[static_cast<size_t>(idx)] < fired);
                cell.setFillColor(empty ? kEmptyColor : kLoadedColor);
                window.draw(cell);
            }
        }

        // 换弹滑动条：覆盖该块整个网格宽度，底边固定，向上长。
        if (d.reloading && d.reloadProgress > 0.f) {
            const float p = std::clamp(d.reloadProgress, 0.f, 1.f);
            const float h = m_gridH * p;
            sf::RectangleShape bar({m_gridW, h});
            bar.setPosition({gx + kBasePadPx,
                             gridY + kBasePadPx + (m_gridH - h)});
            bar.setFillColor(kReloadBar);
            window.draw(bar);
        }

        // 重装次数：底部分段条，总宽 = 基底宽，段间固定间隔。
        const int n = std::max(0, d.reloadsMax);
        if (n > 0) {
            const float totalGap = static_cast<float>(n - 1) * kStripSegGapPx;
            if (m_baseW > totalGap) {
                const int remaining = std::clamp(d.reloads, 0, n);
                const int used = n - remaining;
                const float segW = (m_baseW - totalGap) / static_cast<float>(n);
                const float y = gridY + m_baseH + kStripGapPx;

                float x = gx;
                for (int s = 0; s < n; ++s) {
                    const float w = (s == n - 1) ? (gx + m_baseW - x) : segW;
                    sf::RectangleShape seg({w, kStripHPx});
                    seg.setPosition({x, y});
                    seg.setFillColor(s < used ? kStripUsed : kStripOn);
                    window.draw(seg);
                    x += w + kStripSegGapPx;
                }
            }
        }

        // 上方：当前备弹/总量；下方：当前重装/总量。
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%d/%d", d.rounds, d.capacity);
        m_topText[i].setText(buf);
        m_topText[i].setLeftCentered(
            {gx, m_pos.y + kTextLineH * 0.5f});
        m_topText[i].draw(window);

        std::snprintf(buf, sizeof(buf), "%d/%d", d.reloads, d.reloadsMax);
        m_bottomText[i].setText(buf);
        m_bottomText[i].setLeftCentered(
            {gx, gridY + m_baseH + m_stripBlock + kTextLineH * 0.5f});
        m_bottomText[i].draw(window);
    }

    // 模块名：整组最右一份，垂直对齐巧克力块中心。
    if (!m_moduleName.empty()) {
        m_nameText.setText(m_moduleName);
        m_nameText.setLeftCentered(
            {m_pos.x + m_totalW + kTextGapPx, m_pos.y + kTextLineH * 0.5f});
        m_nameText.draw(window);
    }
}
