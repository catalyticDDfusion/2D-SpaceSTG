#include "HudWindow.h"
#include "UiTheme.h"
#include "layout/DefaultLayout.h"
#include <algorithm>
#include <cmath>

using namespace HUDLayout;

namespace {
constexpr float kPad = HUD_WINDOW_PAD;   // 框相对内容的外扩（与 refreshWindowBases 共用）
} // namespace

HudWindow::HudWindow(const sf::FloatRect& contentBase)
    : m_base(contentBase)
{
    m_titleText.setCharacterSize(HUD_TITLE_FONT);
    m_titleText.setLetterSpacing(1.35f);
    m_titleText.setColor(HUD_TITLE_TEXT);

    m_arrow.setPointCount(3);
    m_arrow.setFillColor(HUD_ARROW);
}

// ── 几何 ──

// 整框矩形：顶部固定（标题栏位置不变），底部随折叠动画上移。
//   展开高 = 内容高 + 上下 pad + 标题栏高；折叠高 = 标题栏高。
sf::FloatRect HudWindow::boxRect() const {
    const float openH = m_base.size.y + kPad * 2.f + HUD_TITLE_H;
    const float h = openH * (1.f - m_foldT) + HUD_TITLE_H * m_foldT;
    return sf::FloatRect(
        {m_base.position.x - kPad + m_offset.x,
         m_base.position.y - kPad - HUD_TITLE_H + m_offset.y},
        {m_base.size.x + kPad * 2.f, h});
}

sf::FloatRect HudWindow::titleBarRect() const {
    const sf::FloatRect b = boxRect();
    return sf::FloatRect(b.position, {b.size.x, HUD_TITLE_H});
}

sf::FloatRect HudWindow::arrowRect() const {
    const sf::FloatRect tb = titleBarRect();
    return sf::FloatRect(
        {tb.position.x + tb.size.x - HUD_ARROW_MARGIN - HUD_ARROW_W,
         tb.position.y + (tb.size.y - HUD_ARROW_H) * 0.5f},
        {HUD_ARROW_W, HUD_ARROW_H});
}

sf::FloatRect HudWindow::lockRect() const {
    const sf::FloatRect ar = arrowRect();   // 锁位于三角左侧
    return sf::FloatRect(
        {ar.position.x - HUD_LOCK_GAP - HUD_LOCK_W,
         ar.position.y + (ar.size.y - HUD_LOCK_H) * 0.5f},
        {HUD_LOCK_W, HUD_LOCK_H});
}

// ── 动画 ──

void HudWindow::setCollapsed(bool collapsed) {
    m_collapsed = collapsed;
    m_foldT = collapsed ? 1.f : 0.f;   // 直接到位（初始化用，不播过渡动画）
}

void HudWindow::update(float dt) {
    const float target = m_collapsed ? 1.f : 0.f;
    const float step = (HUD_FOLD_SECONDS > 0.f) ? dt / HUD_FOLD_SECONDS : 1.f;
    if (m_foldT < target)
        m_foldT = std::min(target, m_foldT + step);
    else
        m_foldT = std::max(target, m_foldT - step);
}

// 拖动松手：外框到【吸附目标】的距离 < HUD_SNAP_DISTANCE 时吸附。
// ★ 目标不是“屏幕边”本身：顶部留 HUD_SNAP_MARGIN_TOP（= 标题栏高度），
//   让吸附后的外框仍保持新设计的顶边留白；左右/底部贴屏幕边。
// ★ 用“到目标的绝对距离”而不是“是否进入边缘区间”：默认位置本身就贴着目标，
//   松手不会被误判成需要跳一下。
void HudWindow::snapToEdges(const sf::RenderWindow& window) {
    const sf::FloatRect box = boxRect();
    const sf::Vector2f ws(static_cast<float>(window.getSize().x),
                          static_cast<float>(window.getSize().y));

    // X：左 0 / 右 (窗口宽 − 框宽)，取更近的一侧
    const float targetXL = 0.f;
    const float targetXR = ws.x - box.size.x;
    const float dxL = std::abs(box.position.x - targetXL);
    const float dxR = std::abs(box.position.x - targetXR);
    if (std::min(dxL, dxR) < HUD_SNAP_DISTANCE) {
        const float target = (dxL <= dxR) ? targetXL : targetXR;
        m_offset.x += target - box.position.x;
    }

    // Y：顶部留白 / 底部贴边，取更近的一侧
    const float targetYT = HUD_SNAP_MARGIN_TOP;
    const float targetYB = ws.y - box.size.y;
    const float dyT = std::abs(box.position.y - targetYT);
    const float dyB = std::abs(box.position.y - targetYB);
    if (std::min(dyT, dyB) < HUD_SNAP_DISTANCE) {
        const float target = (dyT <= dyB) ? targetYT : targetYB;
        m_offset.y += target - box.position.y;
    }
}

// ── 事件 ──

bool HudWindow::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const sf::Vector2f mouse(static_cast<float>(mp.x), static_cast<float>(mp.y));

    // 内容区事件优先（仅展开态）：内容坐标 = 屏幕 − 拖动位移（同 render 的 view）；消费后不再拖拽。
    if (m_contentSink && m_foldT < 0.5f && m_contentSink(event, mouse - m_offset))
        return true;

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) {
            // 三角按钮 → 切换折叠（优先于拖动）
            if (arrowRect().contains(mouse)) {
                m_collapsed = !m_collapsed;
                return true;
            }
            // 锁按钮 → 切换锁定/解锁
            if (lockRect().contains(mouse)) {
                m_locked = !m_locked;
                return true;
            }
            // 未锁定时，框内其余处 → 拖动整块
            if (!m_locked && boxRect().contains(mouse)) {
                m_dragging = true;
                m_dragMouse = mouse;
                return true;
            }
        }
    }
    if (m_dragging) {
        if (event.is<sf::Event::MouseMoved>()) {
            m_offset += mouse - m_dragMouse;
            m_dragMouse = mouse;
            return true;
        }
        if (const auto* mr = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (mr->button == sf::Mouse::Button::Left) {
                m_dragging = false;
                snapToEdges(window);   // 松手吸附到窗口边缘
                return true;
            }
        }
    }
    return false;
}

// ── 渲染 ──

// 锁图标：上方半圆环（锁环）+ 下方锁体。锁定 = 实心，解锁 = 只描边。
void HudWindow::drawLock(sf::RenderWindow& window) const {
    const sf::FloatRect lr = lockRect();
    const sf::Color col = m_locked ? HUD_LOCK_ON : HUD_LOCK_OFF;

    const float ringR = HUD_LOCK_W * 0.26f;
    sf::CircleShape shackle(ringR);
    shackle.setOrigin({ringR, ringR});
    shackle.setPosition({lr.position.x + lr.size.x * 0.5f,
                         lr.position.y + lr.size.y * 0.40f});
    shackle.setFillColor(sf::Color::Transparent);
    shackle.setOutlineThickness(1.f);
    shackle.setOutlineColor(col);
    window.draw(shackle);

    const float bodyW = HUD_LOCK_W * 0.62f;
    const float bodyH = HUD_LOCK_H * 0.42f;
    sf::RectangleShape body({bodyW, bodyH});
    body.setPosition({lr.position.x + (lr.size.x - bodyW) * 0.5f,
                      lr.position.y + lr.size.y - bodyH - 1.f});
    if (m_locked) {
        body.setFillColor(col);
        body.setOutlineThickness(0.f);
    } else {
        body.setFillColor(sf::Color::Transparent);
        body.setOutlineThickness(1.f);
        body.setOutlineColor(col);
    }
    window.draw(body);
}

void HudWindow::render(sf::RenderWindow& window) {
    const sf::FloatRect box = boxRect();

    // 半透明灰色方块（无边框）
    sf::RectangleShape bg(box.size);
    bg.setPosition(box.position);
    bg.setFillColor(HUD_BOX);
    window.draw(bg);

    // 内容：viewport 裁剪到框内 + 平移 view（内容位置不动，整块随拖动位移）
    const sf::Vector2u ws = window.getSize();
    if (box.size.x > 0.f && box.size.y > 0.f && ws.x > 0 && ws.y > 0) {
        const sf::View saved = window.getView();
        const sf::Vector2f winSize(static_cast<float>(ws.x), static_cast<float>(ws.y));
        sf::View v = saved;
        v.setViewport(sf::FloatRect(
            {box.position.x / winSize.x, box.position.y / winSize.y},
            {box.size.x / winSize.x, box.size.y / winSize.y}));
        v.setSize(box.size);
        v.setCenter(box.position + box.size * 0.5f - m_offset);
        window.setView(v);
        m_panel.render(window);
        window.setView(saved);
    }

    // ── 标题栏：发丝下划线 + 标题 + 右侧 chevron 折叠按钮 ──
    const sf::FloatRect tb = titleBarRect();
    m_titleText.setText(m_title);
    m_titleText.setLeftCentered(
        {tb.position.x + HUD_TITLE_TEXT_DX, tb.position.y + tb.size.y * 0.5f});
    m_titleText.draw(window);
    UiTheme::drawHLine(window, tb.position.x + HUD_TITLE_TEXT_DX,
                       tb.position.x + tb.size.x - HUD_TITLE_TEXT_DX * 2.f,
                       tb.position.y + tb.size.y - 1.f, UiTheme::paper(30), 1.f);

    // chevron：展开朝下、折叠朝右（两段 1px 折线，比实心三角轻）
    const sf::FloatRect ar = arrowRect();
    const float cx = ar.position.x + ar.size.x * 0.5f;
    const float cy = ar.position.y + ar.size.y * 0.5f;
    const float s = 3.6f;
    sf::VertexArray chevron(sf::PrimitiveType::Lines);
    if (m_foldT < 0.5f) {
        chevron.append(sf::Vertex{{cx - s, cy - s * 0.45f}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx, cy + s * 0.55f}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx, cy + s * 0.55f}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx + s, cy - s * 0.45f}, HUD_ARROW});
    } else {
        chevron.append(sf::Vertex{{cx - s * 0.45f, cy - s}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx + s * 0.55f, cy}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx + s * 0.55f, cy}, HUD_ARROW});
        chevron.append(sf::Vertex{{cx - s * 0.45f, cy + s}, HUD_ARROW});
    }
    window.draw(chevron);

    // 锁定按钮（折叠三角左侧）
    drawLock(window);
}
