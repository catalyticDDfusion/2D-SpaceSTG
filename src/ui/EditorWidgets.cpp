#include "EditorWidgets.h"
#include "../core/Utility.h"
#include <SFML/Graphics.hpp>
#include <algorithm>

// ============================================================
// 编辑器主题色
// ============================================================
namespace {
const sf::Color COL_LABEL(150, 158, 170);
const sf::Color COL_TEXT(222, 227, 233);
const sf::Color COL_BOX_BG(30, 36, 44);
const sf::Color COL_BOX_BORDER(66, 76, 90);
const sf::Color COL_BOX_FOCUS(120, 165, 255);
const sf::Color COL_ROW_HOVER(58, 68, 82);
const sf::Color COL_ROW_SEL(46, 74, 108);

float textBaselineY(const sf::Text& t, float boxY, float boxH) {
    sf::FloatRect b = t.getLocalBounds();
    return boxY + (boxH - (b.position.y + b.size.y)) * 0.5f - b.position.y;
}
}  // namespace

// ============================================================
// TextInput
// ============================================================

TextInput::TextInput()
    : m_labelText(getSharedFont()),
      m_text(getSharedFont())
{
    m_labelText.setCharacterSize(18);
    m_labelText.setFillColor(COL_LABEL);
    m_text.setCharacterSize(18);
    m_text.setFillColor(COL_TEXT);

    m_box.setFillColor(COL_BOX_BG);
    m_box.setOutlineThickness(1.f);
    m_box.setOutlineColor(COL_BOX_BORDER);

    m_cursor.setFillColor(sf::Color(255, 255, 255, 220));
    m_cursor.setSize(sf::Vector2f(1.5f, 20.f));
    m_size = sf::Vector2f(210.f, 26.f);
}

void TextInput::setPosition(const sf::Vector2f& pos) {
    m_pos = pos;
    m_box.setPosition(pos);
}

void TextInput::setSize(const sf::Vector2f& size) {
    m_size = size;
    m_box.setSize(size);
}

void TextInput::setFontSize(unsigned size) {
    m_labelText.setCharacterSize(size);
    m_text.setCharacterSize(size);
}

void TextInput::setValue(const std::string& s) {
    m_value = s;
    if (!m_focused) m_disp = s;
}

void TextInput::releaseFocus() {
    if (m_focused) commit();
    m_focused = false;
}

void TextInput::commit() {
    m_value = m_disp;
    if (m_onCommit) m_onCommit(m_value);
}

void TextInput::cancel() {
    m_disp = m_value;
}

sf::FloatRect TextInput::getBoxBounds() const {
    return sf::FloatRect(m_pos, m_size);
}

bool TextInput::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    if (event.is<sf::Event::MouseButtonPressed>()) {
        const auto* mb = event.getIf<sf::Event::MouseButtonPressed>();
        if (mb->button != sf::Mouse::Button::Left) return false;
        sf::Vector2f p = window.mapPixelToCoords(sf::Mouse::getPosition(window));
        bool inside = getBoxBounds().contains(p);
        if (m_focused) {
            if (inside) {
                m_cursorPos = static_cast<int>(m_disp.size());
                return true;
            }
            commit();                       // 点外部 → 提交并失焦
            m_focused = false;
            return false;                   // 让点击继续落到下层控件
        }
        if (inside) {
            m_focused = true;
            m_disp = m_value;
            m_cursorPos = static_cast<int>(m_disp.size());
            return true;
        }
        return false;
    }

    if (!m_focused) return false;

    if (event.is<sf::Event::KeyPressed>()) {
        const auto* k = event.getIf<sf::Event::KeyPressed>();
        switch (k->code) {
        case sf::Keyboard::Key::Backspace:
            if (m_cursorPos > 0) {
                m_disp.erase(static_cast<size_t>(m_cursorPos - 1), 1);
                --m_cursorPos;
            }
            return true;
        case sf::Keyboard::Key::Delete:
            if (m_cursorPos < static_cast<int>(m_disp.size())) {
                m_disp.erase(static_cast<size_t>(m_cursorPos), 1);
            }
            return true;
        case sf::Keyboard::Key::Enter:
            commit();
            m_focused = false;
            return true;
        case sf::Keyboard::Key::Escape:
            cancel();
            m_focused = false;
            return true;
        case sf::Keyboard::Key::Left:
            if (m_cursorPos > 0) --m_cursorPos;
            return true;
        case sf::Keyboard::Key::Right:
            if (m_cursorPos < static_cast<int>(m_disp.size())) ++m_cursorPos;
            return true;
        default:
            return false;
        }
    }

    if (event.is<sf::Event::TextEntered>()) {
        const auto* te = event.getIf<sf::Event::TextEntered>();
        char32_t ch = te->unicode;
        if (ch < 32) return true;   // 控制字符（含 Tab）忽略
        std::string s;
        // 只接受 ASCII 可打印（编辑器输入为英文数字，规避 IME）
        if (ch < 128) s += static_cast<char>(ch);
        if (!s.empty()) {
            m_disp.insert(static_cast<size_t>(m_cursorPos), s);
            ++m_cursorPos;
        }
        return true;
    }

    return false;
}

void TextInput::render(sf::RenderWindow& window) {
    // 标签：右对齐到输入框左侧
    m_labelText.setOrigin(sf::Vector2f(0.f, 0.f));
    sf::FloatRect lb = m_labelText.getLocalBounds();
    m_labelText.setPosition(sf::Vector2f(m_pos.x - 10.f - lb.size.x,
                                         textBaselineY(m_labelText, m_pos.y, m_size.y)));
    window.draw(m_labelText);

    m_box.setPosition(m_pos);
    m_box.setSize(m_size);
    if (m_focused) {
        m_box.setOutlineColor(COL_BOX_FOCUS);
        m_box.setOutlineThickness(1.5f);
    } else {
        m_box.setOutlineColor(COL_BOX_BORDER);
        m_box.setOutlineThickness(1.f);
    }
    window.draw(m_box);

    m_text.setString(m_focused ? m_disp : m_value);
    m_text.setOrigin(sf::Vector2f(0.f, 0.f));
    m_text.setPosition(sf::Vector2f(m_pos.x + 8.f, textBaselineY(m_text, m_pos.y, m_size.y)));
    window.draw(m_text);

    if (m_focused) {
        float cx = m_pos.x + 8.f + m_text.findCharacterPos(static_cast<size_t>(m_cursorPos)).x;
        m_cursor.setPosition(sf::Vector2f(cx, m_pos.y + (m_size.y - 20.f) * 0.5f));
        window.draw(m_cursor);
    }
}

// ============================================================
// Dropdown
// ============================================================

Dropdown::Dropdown()
    : m_labelText(getSharedFont()),
      m_text(getSharedFont())
{
    m_labelText.setCharacterSize(18);
    m_labelText.setFillColor(COL_LABEL);
    m_text.setCharacterSize(18);
    m_text.setFillColor(COL_TEXT);

    m_box.setFillColor(COL_BOX_BG);
    m_box.setOutlineThickness(1.f);
    m_box.setOutlineColor(COL_BOX_BORDER);
    m_size = sf::Vector2f(210.f, 26.f);
}

void Dropdown::setPosition(const sf::Vector2f& pos) {
    m_pos = pos;
    m_box.setPosition(pos);
}

void Dropdown::setSize(const sf::Vector2f& size) {
    m_size = size;
    m_box.setSize(size);
}

void Dropdown::setFontSize(unsigned size) {
    m_labelText.setCharacterSize(size);
    m_text.setCharacterSize(size);
}

sf::FloatRect Dropdown::getBoxBounds() const {
    return sf::FloatRect(m_pos, m_size);
}

bool Dropdown::handleEvent(const sf::Event& event, const sf::RenderWindow& window) {
    if (!event.is<sf::Event::MouseButtonPressed>()) return false;
    const auto* mb = event.getIf<sf::Event::MouseButtonPressed>();
    if (mb->button != sf::Mouse::Button::Left) return false;

    sf::Vector2f p = window.mapPixelToCoords(sf::Mouse::getPosition(window));

    if (!m_open) {
        if (getBoxBounds().contains(p)) { m_open = true; return true; }
        return false;
    }

    // 展开中：选项行命中
    float rowH = m_size.y;
    for (int i = 0; i < static_cast<int>(m_options.size()); ++i) {
        sf::FloatRect r({m_pos.x, m_pos.y + m_size.y + 1.f + i * (rowH + 1.f)},
                        {m_size.x, rowH});
        if (r.contains(p)) {
            m_selected = i;
            m_open = false;
            if (m_onChange) m_onChange(i);
            return true;
        }
    }
    // 点控件本体 → 收起
    if (getBoxBounds().contains(p)) { m_open = false; return true; }
    // 点外部 → 收起并消费
    m_open = false;
    return true;
}

void Dropdown::render(sf::RenderWindow& window) {
    m_labelText.setOrigin(sf::Vector2f(0.f, 0.f));
    sf::FloatRect lb = m_labelText.getLocalBounds();
    m_labelText.setPosition(sf::Vector2f(m_pos.x - 10.f - lb.size.x,
                                         textBaselineY(m_labelText, m_pos.y, m_size.y)));
    window.draw(m_labelText);

    m_box.setPosition(m_pos);
    m_box.setSize(m_size);
    m_box.setOutlineColor(m_open ? COL_BOX_FOCUS : COL_BOX_BORDER);
    m_box.setOutlineThickness(m_open ? 1.5f : 1.f);
    window.draw(m_box);

    // 当前选项文本
    std::string cur = (m_selected >= 0 && m_selected < static_cast<int>(m_options.size()))
                    ? m_options[static_cast<size_t>(m_selected)] : "";
    m_text.setString(cur);
    m_text.setOrigin(sf::Vector2f(0.f, 0.f));
    m_text.setPosition(sf::Vector2f(m_pos.x + 8.f, textBaselineY(m_text, m_pos.y, m_size.y)));
    window.draw(m_text);

    // 下拉箭头
    sf::Text arrow(getSharedFont(), "v");
    arrow.setCharacterSize(16);
    arrow.setFillColor(COL_TEXT);
    sf::FloatRect ab = arrow.getLocalBounds();
    arrow.setPosition(sf::Vector2f(m_pos.x + m_size.x - ab.size.x - 8.f,
                                   textBaselineY(arrow, m_pos.y, m_size.y)));
    window.draw(arrow);

    if (!m_open) return;

    // 展开列表
    float rowH = m_size.y;
    m_rowRects.clear();
    for (int i = 0; i < static_cast<int>(m_options.size()); ++i) {
        sf::RectangleShape row;
        row.setSize(sf::Vector2f(m_size.x, rowH));
        row.setFillColor(i == m_selected ? COL_ROW_SEL : COL_BOX_BG);
        row.setOutlineThickness(1.f);
        row.setOutlineColor(COL_BOX_BORDER);
        row.setPosition(sf::Vector2f(m_pos.x, m_pos.y + m_size.y + 1.f + i * (rowH + 1.f)));
        window.draw(row);

        sf::Text opt(getSharedFont(), m_options[static_cast<size_t>(i)]);
        opt.setCharacterSize(18);
        opt.setFillColor(COL_TEXT);
        opt.setPosition(sf::Vector2f(m_pos.x + 8.f, textBaselineY(opt, row.getPosition().y, rowH)));
        window.draw(opt);
        m_rowRects.push_back(row);
    }
}
