#include "WeaponSelectBox.h"
#include "layout/DefaultLayout.h"
#include "../contract/CommandQueue.h"
#include <algorithm>
#include <cstdio>
#include <unordered_map>

using namespace HUDLayout;

namespace {

// 行高按行种类取：段标题只有文字，保持紧凑；选项行要容纳图标/竖条/三行数字。
float rowH(bool header) {
    return header ? WEAPON_BOX_HEADER_H : WEAPON_BOX_ROW_H;
}

// ── 武器图标 ──
// 约定：assets/icons/<显示名>.png（显示名 = 行标签，见 DefaultLayout 的说明）。
// ★ 本游戏原本完全无贴图依赖（README 自述"全程序化生成"），这是【第一处纹理资产】。
//   故设计成"可缺失"：加载失败只让该行退化为占位符，不报错、不影响其它行。
// ★ 失败也要缓存：否则每帧都去撞文件系统。
const sf::Texture* iconFor(const std::string& name) {
    struct Entry {
        bool loaded = false;
        bool ok     = false;
        sf::Texture tex;
    };
    static std::unordered_map<std::string, Entry> cache;
    Entry& e = cache[name];
    if (!e.loaded) {
        e.loaded = true;
        e.ok     = e.tex.loadFromFile("assets/icons/" + name + ".png");
        if (e.ok) e.tex.setSmooth(true);
    }
    return e.ok ? &e.tex : nullptr;
}

} // namespace

WeaponSelectBox::WeaponSelectBox() {
    m_text.setCharacterSize(WEAPON_BOX_FONT);
    m_border.setFillColor(sf::Color::Transparent);
    m_border.setOutlineThickness(1.f);
    m_border.setOutlineColor(WEAPON_BOX_BORDER);
    m_scrollBar.setFillColor(WEAPON_BOX_SCROLLBAR);
}

// ============================================================
// 读遥测 → 重建行表
// ============================================================
// ★ 为什么用 id 而不是行号定位导弹：候选行序由弹架内槽序决定，会随装配变化漂移；
//   而 id 是注册表驻留字符串（进程级存活），可以直接塞进 UICommand 交给执行层解析。
//   gunSlot 则可以用下标：遥测的 slots 与 Gun::m_slots 同序同下标（见 ShipPlayer::snapshot）。

void WeaponSelectBox::bind(const TelemetrySnapshot& snap) {
    m_rows.clear();

    // ── 主炮段：列首门主炮的各槽 ──
    if (!snap.mainGuns.empty()) {
        Row head;
        head.kind  = Row::Kind::Header;
        head.label = "主炮";
        m_rows.push_back(std::move(head));

        const auto& t = snap.mainGuns.front();
        for (int i = 0; i < static_cast<int>(t.slots.size()); ++i) {
            const auto& s = t.slots[static_cast<std::size_t>(i)];
            Row r;
            r.kind     = Row::Kind::GunSlot;
            r.gunSlot  = i;
            r.selected = (i == t.currentSlot);
            r.enabled  = t.alive && s.ammo > 0.f;
            r.ammo     = s.ammo;       // 竖条与数字列的输入
            r.capacity = s.capacity;
            r.label    = std::string(s.name && *s.name ? s.name : "?");
            m_rows.push_back(std::move(r));
        }
    }

    // ── 导弹段：列各弹种 ──
    if (!snap.missiles.empty()) {
        Row head;
        head.kind  = Row::Kind::Header;
        head.label = "导弹";
        m_rows.push_back(std::move(head));

        for (const auto& m : snap.missiles) {
            Row r;
            r.kind      = Row::Kind::MissileType;
            r.missileId = m.id;            // 驻留字符串，直接引用不拷贝
            r.selected  = m.selected;
            r.enabled   = m.count > 0;
            r.ammo      = static_cast<float>(m.count);
            r.capacity  = static_cast<float>(m.capacity);
            r.label     = std::string(m.name && *m.name ? m.name : "?");
            m_rows.push_back(std::move(r));
        }
    }

    // ★ 必须【每帧】重排，不能只在"行数变化"时重排：
    //   m_rows.clear() 会销毁旧行，push_back 出的新行 rect 全是默认的 (0,0 0x0)。
    //   若此时行数恰好与上帧相同，就检测不到"几何需要重算" → rect 永久停在 0x0，
    //   表现为：边框看着正常（m_border 还留着上次 relayout 的值），但行既不显示、
    //   也点不中（contains() 对 0 面积恒为 false）。
    //   代价只有几行算术，换来"几何与行表永不脱节"。
    relayout();
}

// ============================================================
// 布局
// ============================================================

void WeaponSelectBox::layoutForWindow(const sf::RenderWindow& window) {
    m_winSize = window.getSize();
    relayout();
}

sf::FloatRect WeaponSelectBox::innerRect() const {
    return sf::FloatRect({m_box.position.x + WEAPON_BOX_PAD,
                          m_box.position.y + WEAPON_BOX_PAD},
                         {m_box.size.x - 2.f * WEAPON_BOX_PAD,
                          m_box.size.y - 2.f * WEAPON_BOX_PAD});
}

void WeaponSelectBox::relayout() {
    // 内容高 = 各行之和（段标题前留额外空档；标题行比选项行矮）
    m_contentH = 0.f;
    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        if (i > 0 && m_rows[i].kind == Row::Kind::Header) m_contentH += WEAPON_BOX_GROUP_GAP;
        m_contentH += rowH(m_rows[i].kind == Row::Kind::Header);
    }

    // 框高夹在 MAX_H 内：内容再多也不无限长，多出来的部分靠滚轮看
    const float boxH = std::min(m_contentH + 2.f * WEAPON_BOX_PAD, WEAPON_BOX_MAX_H);

    // 右下角锚定（贴右下缘）
    const float right  = static_cast<float>(m_winSize.x) - WEAPON_BOX_MARGIN;
    const float bottom = static_cast<float>(m_winSize.y) - WEAPON_BOX_MARGIN;
    m_box = sf::FloatRect({right - WEAPON_BOX_W, bottom - boxH},
                          {WEAPON_BOX_W, boxH});

    m_border.setSize({WEAPON_BOX_W, boxH});
    m_border.setPosition(m_box.position);

    // ★ 滚动位移每次都要重夹：行数变化、窗口尺寸变化、MAX_H 调整都可能让上限变小，
    //   否则会停在"滚过头"的位置上，露出空白。
    const float maxScroll = std::max(0.f, m_contentH - innerRect().size.y);
    m_scroll = std::clamp(m_scroll, 0.f, maxScroll);

    // 逐行矩形：命中判定与绘制共用同一份，避免两处各算一遍而错位。
    // y 减去滚动位移 → 滚出可见区的行其 rect 落在框外（绘制被 viewport 裁掉、
    // 命中被 innerRect 二次挡掉，见 handleEvent）。
    float y = m_box.position.y + WEAPON_BOX_PAD - m_scroll;
    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        if (i > 0 && m_rows[i].kind == Row::Kind::Header) y += WEAPON_BOX_GROUP_GAP;
        const float h = rowH(m_rows[i].kind == Row::Kind::Header);
        m_rows[i].rect = sf::FloatRect({m_box.position.x + WEAPON_BOX_PAD, y},
                                       {WEAPON_BOX_W - 2.f * WEAPON_BOX_PAD, h});
        y += h;
    }
}

// ============================================================
// 输入
// ============================================================

void WeaponSelectBox::handleEvent(const sf::Event& event,
                                  const sf::RenderWindow& window,
                                  CommandQueue& cmdQueue) {
    (void)window;

    // ── 滚轮：只在指针位于框内时响应 —— 与常规列表一致，不抢别处的滚轮 ──
    if (const auto* ws = event.getIf<sf::Event::MouseWheelScrolled>()) {
        const sf::Vector2f p(static_cast<float>(ws->position.x),
                             static_cast<float>(ws->position.y));
        if (!m_box.contains(p)) return;
        const float maxScroll = std::max(0.f, m_contentH - innerRect().size.y);
        m_scroll = std::clamp(m_scroll - ws->delta * WEAPON_BOX_SCROLL_STEP, 0.f, maxScroll);
        return;
    }

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button != sf::Mouse::Button::Left) return;
        const sf::Vector2f p(static_cast<float>(mb->position.x),
                             static_cast<float>(mb->position.y));
        const sf::FloatRect vis = innerRect();   // 可见区：滚出去的行既看不见也不该点中

        for (const Row& r : m_rows) {
            if (r.kind == Row::Kind::Header || !r.enabled) continue;
            if (!r.rect.contains(p)) continue;
            if (p.y < vis.position.y || p.y > vis.position.y + vis.size.y) continue;

            if (r.kind == Row::Kind::GunSlot) {
                UICommand c;
                c.type     = UICommandType::GunAmmoSelect;
                c.intParam = r.gunSlot;
                cmdQueue.push(c);
            } else {
                UICommand c;
                c.type     = UICommandType::MissileAmmoSelect;
                c.strParam = r.missileId;   // 驻留字符串，生命周期覆盖本帧消费
                cmdQueue.push(c);
            }
            return;   // 一次点击只发一条命令
        }
    }
}

bool WeaponSelectBox::capturesPixel(const sf::Vector2i& pixel) const {
    return m_box.contains(sf::Vector2f(static_cast<float>(pixel.x),
                                       static_cast<float>(pixel.y)));
}

// ============================================================
// 绘制
// ============================================================

void WeaponSelectBox::render(sf::RenderWindow& window) {
    window.draw(m_border);

    // 悬停行：UI 视图是 1:1 窗口像素空间，故鼠标像素可直接与行矩形比较
    const sf::Vector2i mp = sf::Mouse::getPosition(window);
    const sf::Vector2f mpf(static_cast<float>(mp.x), static_cast<float>(mp.y));
    int hover = -1;
    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];
        if (r.kind == Row::Kind::Header || !r.enabled) continue;
        if (r.rect.contains(mpf)) { hover = static_cast<int>(i); break; }
    }

    // ── 行内容：视口裁剪到框内（复用 HudWindow::render 的做法）──
    // 滚出可见区的行其 rect 落在框外，靠这层 viewport 被干净切掉；
    // 否则半行会溢出边框、压到框外的画面上。
    const sf::Vector2u ws = window.getSize();
    const sf::FloatRect vis = innerRect();
    if (ws.x > 0 && ws.y > 0 && vis.size.x > 0.f && vis.size.y > 0.f) {
        const sf::View saved = window.getView();
        const sf::Vector2f winSize(static_cast<float>(ws.x), static_cast<float>(ws.y));
        sf::View v = saved;
        v.setViewport(sf::FloatRect({vis.position.x / winSize.x, vis.position.y / winSize.y},
                                    {vis.size.x / winSize.x, vis.size.y / winSize.y}));
        v.setSize(vis.size);
        v.setCenter(vis.position + vis.size * 0.5f);
        window.setView(v);
        drawRows(window, hover);
        window.setView(saved);
    }

    // 滚动指示条：只在"内容比可见区高"时画。没有它，滚轮是不可发现的
    // （看起来就像弹种被截断了），故虽然草图没画，仍补上这一根细条。
    if (m_contentH > vis.size.y + 0.5f) {
        const float thumbH = vis.size.y * (vis.size.y / m_contentH);
        const float t      = m_scroll / (m_contentH - vis.size.y);
        m_scrollBar.setSize({WEAPON_BOX_SCROLLBAR_W, thumbH});
        m_scrollBar.setPosition({m_box.position.x + m_box.size.x
                                     - WEAPON_BOX_PAD * 0.5f - WEAPON_BOX_SCROLLBAR_W * 0.5f,
                                 vis.position.y + (vis.size.y - thumbH) * t});
        window.draw(m_scrollBar);
    }
}

// ============================================================
// 行内容（只在裁剪视图内调用）
// ============================================================

void WeaponSelectBox::drawRows(sf::RenderWindow& window, int hover) {
    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];

        // 行底色：选中 > 悬停
        sf::Color bg = sf::Color::Transparent;
        if (r.selected)                    bg = WEAPON_BOX_SEL_BG;
        else if (static_cast<int>(i) == hover) bg = WEAPON_BOX_HOVER;
        if (bg.a > 0) {
            m_rowBg.setSize(r.rect.size);
            m_rowBg.setPosition(r.rect.position);
            m_rowBg.setFillColor(bg);
            window.draw(m_rowBg);
        }

        // 文字配色：段标题 > 选中 > 无余量 > 普通
        sf::Color col = WEAPON_BOX_TEXT;
        unsigned  font = WEAPON_BOX_FONT;
        if (r.kind == Row::Kind::Header) { col = WEAPON_BOX_SECTION; font = WEAPON_BOX_HEADER_FONT; }
        else if (r.selected)             col = WEAPON_BOX_SEL;
        else if (!r.enabled)             col = WEAPON_BOX_DIM;

        // ── 段标题：只有一行标题文字 ──
        if (r.kind == Row::Kind::Header) {
            m_text.setCharacterSize(font);
            m_text.setText(r.label);
            m_text.setColor(col);
            m_text.setLeftCentered({r.rect.position.x + WEAPON_BOX_ROW_PAD,
                                    r.rect.position.y + r.rect.size.y * 0.5f});
            m_text.draw(window);
            continue;
        }

        // ── 选项行：图标 | 弹种名 | 竖直余量条 | 三行数字 ──
        // 三列从右往左定：数字列贴右缘，竖条在数字列左侧，名称占剩下的左边，
        // 图标再占最左一格（武器用小图标分别表示）。
        const float rowL = r.rect.position.x + WEAPON_BOX_ROW_PAD;
        const float rowR = r.rect.position.x + r.rect.size.x - WEAPON_BOX_ROW_PAD;
        const float numX = rowR - WEAPON_BOX_NUM_W;
        const float barX = numX - WEAPON_BOX_BAR_GAP - WEAPON_BOX_BAR_W;

        // 图标：有 assets/icons/<显示名>.png 就贴图（等比缩放进 24×24 格），否则画占位符
        const float iconX = rowL;
        const float iconY = r.rect.position.y + (r.rect.size.y - WEAPON_BOX_ICON) * 0.5f;
        if (const sf::Texture* tex = iconFor(r.label)) {
            // ★ SFML 3 的 Sprite 没有默认构造（必须绑定纹理），故逐行就地构造。
            //   Sprite 本质只是"纹理引用 + 变换"，构造成本可忽略，
            //   换来不必为它保留一个可选成员（也就没有"未绑定时是空 Sprite"的隐患）。
            sf::Sprite icon(*tex);
            const sf::Vector2u ts = tex->getSize();
            if (ts.x > 0 && ts.y > 0) {
                float k = WEAPON_BOX_ICON / static_cast<float>(ts.x);
                const float ky = WEAPON_BOX_ICON / static_cast<float>(ts.y);
                if (ky < k) k = ky;          // 等比缩放，取较紧的一轴
                icon.setScale({k, k});
                icon.setPosition({iconX + (WEAPON_BOX_ICON - ts.x * k) * 0.5f,
                                  iconY + (WEAPON_BOX_ICON - ts.y * k) * 0.5f});
            }
            window.draw(icon);
        } else {
            // 占位符：空框 + 中间一短横。
            // 缺图是【正常情况】（素材还没画），不是错误，故用暗色而非告警色。
            m_iconBox.setSize({WEAPON_BOX_ICON, WEAPON_BOX_ICON});
            m_iconBox.setPosition({iconX, iconY});
            m_iconBox.setFillColor(sf::Color::Transparent);
            m_iconBox.setOutlineThickness(1.f);
            m_iconBox.setOutlineColor(WEAPON_BOX_DIM);
            window.draw(m_iconBox);

            m_iconBox.setSize({WEAPON_BOX_ICON * 0.5f, 1.f});
            m_iconBox.setPosition({iconX + WEAPON_BOX_ICON * 0.25f,
                                   iconY + WEAPON_BOX_ICON * 0.5f});
            m_iconBox.setOutlineThickness(0.f);
            m_iconBox.setFillColor(WEAPON_BOX_DIM);
            window.draw(m_iconBox);
        }

        // 弹种名：图标右侧，垂直居中于本行
        m_text.setCharacterSize(font);
        m_text.setText(r.label);
        m_text.setColor(col);
        m_text.setLeftCentered({rowL + WEAPON_BOX_ICON + WEAPON_BOX_ICON_GAP,
                                r.rect.position.y + r.rect.size.y * 0.5f});
        m_text.draw(window);

        // 竖直余量条：先整根衬底，再从底部往上画填充
        const float barTop = r.rect.position.y + WEAPON_BOX_BAR_INSET;
        const float barH   = r.rect.size.y - 2.f * WEAPON_BOX_BAR_INSET;
        m_bar.setPosition({barX, barTop});
        m_bar.setSize({WEAPON_BOX_BAR_W, barH});
        m_bar.setFillColor(WEAPON_BOX_BAR_BG);
        window.draw(m_bar);

        float frac = (r.capacity > 0.f) ? (r.ammo / r.capacity) : 0.f;  // capacity=0 → 不画填充
        if (frac > 1.f) frac = 1.f;   // 余量理论上可超标称容量，条不越界
        if (frac > 0.f && barH > 0.f) {
            const float fillH = barH * frac;
            m_bar.setPosition({barX, barTop + (barH - fillH)});   // 贴底
            m_bar.setSize({WEAPON_BOX_BAR_W, fillH});
            m_bar.setFillColor(WEAPON_BOX_BAR_FILL);
            window.draw(m_bar);
        }

        // 数字列：总量 / 余量 / 百分比（三行等分本行高）
        char capTxt[24], ammoTxt[24], pctTxt[24];
        std::snprintf(capTxt,  sizeof(capTxt),  "%d", static_cast<int>(r.capacity));
        std::snprintf(ammoTxt, sizeof(ammoTxt), "%d", static_cast<int>(r.ammo));
        std::snprintf(pctTxt,  sizeof(pctTxt),  "%d%%",
                      static_cast<int>(r.capacity > 0.f ? r.ammo / r.capacity * 100.f : 0.f));
        const char* numLines[3] = {capTxt, ammoTxt, pctTxt};
        m_text.setCharacterSize(WEAPON_BOX_NUM_FONT);
        m_text.setColor(col);
        for (int k = 0; k < 3; ++k) {
            m_text.setText(numLines[k]);
            m_text.setLeftCentered({numX,
                                    r.rect.position.y + r.rect.size.y * (k + 0.5f) / 3.f});
            m_text.draw(window);
        }
    }
}
