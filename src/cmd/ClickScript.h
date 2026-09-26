#pragma once
#include <SFML/System/Vector2.hpp>
#include <vector>

// ============================================================
// ClickScript — 命令行合成点击（--click）的脚本与调度
// ============================================================
// 为什么需要它：本机是 Wayland 会话，xdotool / XTEST 的合成事件传不进本游戏
// （实测：发送 5 次滚轮后世界区域仅差 1085 px = 纯动画量级，缩放并未发生），
// 于是 HUD 交互无法自动化验证。
// 这里改由【程序自己】合成 sf::Event::MouseButtonPressed/Released，并按时间点注入
// PlayingState::handleEvent —— 与真实点击走的是完全同一条路径（含世界命中与 UI 转发）。
//
// 用法（由 main.cpp 解析）：
//   --click X,Y           关卡开始后 1.0s 在窗口像素 (X,Y) 左键点一次
//   --click X,Y@SECONDS   在 SECONDS 秒时点一次；--click 可重复给，组成一个小脚本
//
// ★ 已知边界（都是刻意保留的）：
//   1) 只合成【事件】。左键开火是【轮询】的（sf::Mouse::isButtonPressed），合成事件
//      不会让它变成按下 —— 所以脚本点击不会开火。对测试更干净，但也因此无法用它
//      验证"点 UI 时撤扳机"那条逻辑。
//   2) Button 类的悬停/松手判定读的是【真实】鼠标位置（sf::Mouse::getPosition），
//      故对依赖 hover 的控件不如对"按事件自带位置命中"的控件（WeaponSelectBox、车钟）可靠。
// ============================================================
class ClickScript {
public:
    struct Item {
        sf::Vector2i pixel;      // 窗口像素（UI 视图 1:1 窗口像素，故可直接比较）
        float        atSec;      // 关卡内时间点（从 PlayingState 首次 update 起算）
        bool         fired = false;
    };

    static ClickScript& getInstance() {
        static ClickScript instance;
        return instance;
    }

    ClickScript(const ClickScript&) = delete;
    ClickScript& operator=(const ClickScript&) = delete;

    void add(const sf::Vector2i& pixel, float atSec) {
        m_items.push_back({pixel, atSec, false});
    }
    bool empty() const { return m_items.empty(); }

    // 推进时间并取出本帧到点、尚未发出的点击（取出即标记已发，每项只发一次）。
    // 由 PlayingState 每帧调用一次。
    std::vector<sf::Vector2i> takeDue(float dt) {
        std::vector<sf::Vector2i> due;
        if (m_items.empty()) return due;
        m_t += dt;
        for (Item& it : m_items) {
            if (!it.fired && m_t >= it.atSec) {
                it.fired = true;
                due.push_back(it.pixel);
            }
        }
        return due;
    }

private:
    ClickScript() = default;
    ~ClickScript() = default;

    std::vector<Item> m_items;
    float m_t = 0.f;   // 脚本内累计时间
};
