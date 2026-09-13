#include "HudWindow.h"
#include "Utility.h"
#include "layout/DefaultLayout.h"
#include <algorithm>

using namespace HUDLayout;

namespace {
constexpr float kPad = HUD_WINDOW_PAD;   // 框相对内容的外扩（与 refreshWindowBases 共用）
// 信息窗背景：HUD_WINDOW_ALPHA 默认 0 = 纯透明（只留文字/滑条/标题栏）
inline const sf::Color kBox(128, 128, 128, HUD_WINDOW_ALPHA);
} // namespace

HudWindow::HudWindow(const sf::FloatRect& contentBase)
    : m_base(contentBase)
    , m_titleText(getSharedFont(), "", HUD_TITLE_FONT)
{
    m_titleText.setFillColor(HUD_TITLE_TEXT);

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

// 拖动松手：框边距窗口边缘 < HUD_SNAP_DISTANCE 时吸附到该边（中间不吸附）
void HudWindow::snapToEdges(const sf::RenderWindow& window) {
    const sf::FloatRect box = boxRect();
    const sf::Vector2f ws(static_cast<float>(window.getSize().x),
                          static_cast<float>(window.getSize().y));

    // 左 / 右
    if (box.position.x < HUD_SNAP_DISTANCE) {
        m_offset.x -= box.position.x;
    } else if (ws.x - (box.position.x + box.size.x) < HUD_SNAP_DISTANCE) {
        m_offset.x += ws.x - (box.position.x + box.size.x);
    }
    // 上 / 下
    if (box.position.y < HUD_SNAP_DISTANCE) {
        m_offset.y -= box.position.y;
    } else if (ws.y - (box.position.y + box.size.y) < HUD_SNAP_DISTANCE) {
        m_offset.y += ws.y - (box.position.y + box.size.y);
    }
}

// ── 事件 ──

void HudWindow::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const sf::Vector2f mouse(static_cast<float>(mp.x), static_cast<float>(mp.y));

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) {
            // 三角按钮 → 切换折叠（优先于拖动）
            if (arrowRect().contains(mouse)) {
                m_collapsed = !m_collapsed;
                return;
            }
            // 锁按钮 → 切换锁定/解锁
            if (lockRect().contains(mouse)) {
                m_locked = !m_locked;
                return;
            }
            // 未锁定时，框内其余处 → 拖动整块
            if (!m_locked && boxRect().contains(mouse)) {
                m_dragging = true;
                m_dragMouse = mouse;
                return;
            }
        }
    }
    if (m_dragging) {
        if (event.is<sf::Event::MouseMoved>()) {
            m_offset += mouse - m_dragMouse;
            m_dragMouse = mouse;
        } else if (const auto* mr = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (mr->button == sf::Mouse::Button::Left) {
                m_dragging = false;
                snapToEdges(window);   // 松手吸附到窗口边缘
            }
        }
    }
}

// ── 渲染 ──

// 锁图标：圆环（锁环）+ 矩形（锁体）。锁定亮色、解锁暗色。
void HudWindow::drawLock(sf::RenderWindow& window) const {
    const sf::FloatRect lr = lockRect();
    const sf::Color col = m_locked ? HUD_LOCK_ON : HUD_LOCK_OFF;

    const float ringR = HUD_LOCK_W * 0.30f;
    sf::CircleShape shackle(ringR);
    shackle.setOrigin({ringR, ringR});
    shackle.setPosition({lr.position.x + lr.size.x * 0.5f,
                         lr.position.y + lr.size.y * 0.42f});
    shackle.setFillColor(sf::Color::Transparent);
    shackle.setOutlineThickness(1.5f);
    shackle.setOutlineColor(col);
    window.draw(shackle);

    const float bodyW = HUD_LOCK_W * 0.72f;
    const float bodyH = HUD_LOCK_H * 0.52f;
    sf::RectangleShape body({bodyW, bodyH});
    body.setPosition({lr.position.x + (lr.size.x - bodyW) * 0.5f,
                      lr.position.y + lr.size.y - bodyH});
    body.setFillColor(col);
    window.draw(body);
}

void HudWindow::render(sf::RenderWindow& window) {
    const sf::FloatRect box = boxRect();

    // 半透明灰色方块（无边框）
    sf::RectangleShape bg(box.size);
    bg.setPosition(box.position);
    bg.setFillColor(kBox);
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

    // ── 标题栏：无边框/背景，仅标题文字 + 右侧斜切三角 ──
    const sf::FloatRect tb = titleBarRect();
    m_titleText.setString(sf::String::fromUtf8(m_title.begin(), m_title.end()));
    const sf::FloatRect lb = m_titleText.getLocalBounds();
    m_titleText.setOrigin({0.f, lb.position.y + lb.size.y * 0.5f});
    m_titleText.setPosition(
        {tb.position.x + HUD_TITLE_TEXT_DX, tb.position.y + tb.size.y * 0.5f});
    window.draw(m_titleText);

    // 斜切三角：展开朝下，折叠朝右
    const sf::FloatRect ar = arrowRect();
    const float cx = ar.position.x + ar.size.x * 0.5f;
    const float cy = ar.position.y + ar.size.y * 0.5f;
    if (m_foldT < 0.5f) {
        m_arrow.setPoint(0, {cx - HUD_ARROW_W * 0.5f, cy - HUD_ARROW_H * 0.25f});
        m_arrow.setPoint(1, {cx + HUD_ARROW_W * 0.5f, cy - HUD_ARROW_H * 0.25f});
        m_arrow.setPoint(2, {cx, cy + HUD_ARROW_H * 0.5f});
    } else {
        m_arrow.setPoint(0, {cx - HUD_ARROW_W * 0.25f, cy - HUD_ARROW_H * 0.5f});
        m_arrow.setPoint(1, {cx - HUD_ARROW_W * 0.25f, cy + HUD_ARROW_H * 0.5f});
        m_arrow.setPoint(2, {cx + HUD_ARROW_W * 0.5f, cy});
    }
    window.draw(m_arrow);

    // 锁定按钮（折叠三角左侧）
    drawLock(window);
}
