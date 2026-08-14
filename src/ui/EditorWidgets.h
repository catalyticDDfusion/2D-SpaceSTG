#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include <string>
#include <vector>

// ============================================================
// EditorWidgets — 舰船编辑器的输入控件（TextInput / Dropdown）
// ============================================================
// 均工作在固定的 1600x1200 逻辑坐标系（编辑器 setDefaultView）。
// handleEvent 返回 true = 事件被消费。
//
// TextInput：单行文本。鼠标点入聚焦，Enter 提交，Esc 取消，
//   点击控件外自动提交（防止丢失修改）。
// Dropdown：下拉选择。点击展开选项列表，再次点击选择。
//   选项值用索引表示（编辑器用 ShipConfigIO::OptionList 对应）。
// ============================================================

class TextInput {
public:
    TextInput();

    void setLabel(const std::string& s) { m_labelText.setString(s); }
    void setPosition(const sf::Vector2f& pos);          // 输入框左上角
    void setSize(const sf::Vector2f& size);
    void setFontSize(unsigned size);

    // 提交值（外部实际使用的当前值）
    void setValue(const std::string& s);
    const std::string& getValue() const { return m_value; }

    // 编辑中（有焦点、光标可见）——编辑器重建字段列表时需跳过聚焦控件
    bool hasFocus() const { return m_focused; }
    void releaseFocus();

    // 提交回调：Enter / 失焦 时触发
    void setOnCommit(std::function<void(const std::string&)> cb) { m_onCommit = std::move(cb); }

    bool handleEvent(const sf::Event& event, const sf::RenderWindow& window);
    void render(sf::RenderWindow& window);

    sf::FloatRect getBoxBounds() const;   // 命中检测/裁剪用

private:
    void commit();   // disp → value + 回调
    void cancel();   // disp 还原为 value

    sf::Text   m_labelText;
    sf::Text   m_text;
    sf::RectangleShape m_box;
    sf::RectangleShape m_cursor;   // 仅聚焦时可见

    std::string m_value;           // 已提交值
    std::string m_disp;            // 编辑中显示文本
    sf::Vector2f m_pos;
    sf::Vector2f m_size;
    std::function<void(const std::string&)> m_onCommit;

    bool m_focused = false;
    int  m_cursorPos = 0;
};

class Dropdown {
public:
    Dropdown();

    void setLabel(const std::string& s) { m_labelText.setString(s); }
    void setPosition(const sf::Vector2f& pos);          // 控件左上角
    void setSize(const sf::Vector2f& size);
    void setFontSize(unsigned size);

    void setOptions(const std::vector<std::string>& opts) { m_options = opts; }
    void setSelected(int idx) { m_selected = (idx < 0) ? 0 : idx; }
    int  getSelected() const { return m_selected; }

    bool isOpen() const { return m_open; }
    void setOnChange(std::function<void(int)> cb) { m_onChange = std::move(cb); }

    bool handleEvent(const sf::Event& event, const sf::RenderWindow& window);
    void render(sf::RenderWindow& window);

    sf::FloatRect getBoxBounds() const;   // 命中检测（仅闭合控件，不含展开列表）

private:
    sf::Text   m_labelText;
    sf::Text   m_text;
    sf::RectangleShape m_box;
    std::vector<sf::RectangleShape> m_rowRects;  // 展开时重建

    std::vector<std::string> m_options;
    int    m_selected = 0;
    bool   m_open = false;
    sf::Vector2f m_pos;
    sf::Vector2f m_size;
    std::function<void(int)> m_onChange;
};
