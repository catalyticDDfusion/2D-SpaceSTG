#pragma once
#include "Page.h"
#include "Widget.h"
#include "RadialMenu.h"          // 与主菜单一致的放射转盘
#include "../world/aimBox.h"
#include <functional>
#include <vector>

namespace Levels { struct LevelDef; }   // 前置声明（仅用指针）

// ============================================================
// LevelSelectPage — 关卡选择页面（主菜单一致的转盘风格）
// ============================================================
// 转盘：关卡项（由 Levels::allLevels() 动态生成）+ 末尾一项 "Return"。
// 选中项吸附在左侧固定位置，右侧显示【当前选中关卡】的简报（名字 + 正文）。
// 交互：点击/回车选中项 = 压入【出击页】（Return 则返回上一层）；
//   出击页 Continue 才真正清栈进关卡 —— 本页只做「预览 + 选择」。
// ============================================================

class LevelSelectPage : public Page {
public:
    LevelSelectPage();

    void handleEvent(const sf::Event& event, sf::RenderWindow& window) override;
    void update(float deltaTime) override;
    void render(sf::RenderWindow& window) override;
    void onEnter() override;
    void onExit() override;

    // 回调设置接口：进入某关（传关卡 id）／返回上一层
    void setOnSelectLevel(std::function<void(int)> callback);
    void setOnBack(std::function<void()> callback);

    // 根据窗口大小重新布局元素
    void layoutForWindow(const sf::RenderWindow& window);

private:
    const Levels::LevelDef* previewLevel() const;   // 当前选中关卡（选中 Return 时为空）

    RadialMenu m_radial;
    MouseCrosshair mouseCrosshair;
    sf::RectangleShape backgroundDim;

    // ── 右侧简报 ──
    TextRender briefTitle;   // 关卡名
    TextRender briefText;    // 简报正文（\n 换行）

    std::function<void(int)> onSelectLevel;
    std::function<void()> onBack;
};
