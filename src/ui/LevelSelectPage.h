#pragma once
#include "Page.h"
#include "MenuList.h"
#include "Widget.h"
#include "../world/aimBox.h"
#include <SFML/Graphics.hpp>
#include <functional>
#include <vector>

namespace Levels { struct LevelDef; }   // 前置声明（仅用指针）

// ============================================================
// LevelSelectPage — 关卡选择页（左索引列表 + 右任务档案卡）
// ============================================================
// 列表项由 Levels::allLevels() 动态生成 + 末尾 "Return"。
// 选中项 → 右侧显示该关的名字 / 简报；点击或回车 = 压入出击页。
// 视觉与主菜单同一套：近黑幕布 + 纸白索引 + 信号红（仅敌方/危险语义）。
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
    void drawCard(sf::RenderWindow& window);

    MenuList     m_menu;
    MouseCrosshair mouseCrosshair;

    TextRender m_header;
    TextRender m_subtitle;
    TextRender m_listLabel;
    TextRender m_hint;

    // 卡片文字
    TextRender m_cardLabel;   // MISSION FILE
    TextRender m_cardIndex;   // 大号序号
    TextRender m_cardName;    // 关卡名
    TextRender m_cardBody;    // 简报正文
    TextRender m_cardFoot;    // ENTER / ESC
    TextRender m_objLabel;    // OBJECTIVES
    TextRender m_obj[5];      // 关卡步骤（来自 LevelDef::steps 的显示文字）
    TextRender m_depLabel;    // DEPLOYMENT
    TextRender m_depKey[2];   // PLAYER / HOSTILES
    TextRender m_depVal[2];   // 玩家舰船文件 / 敌方数量

    sf::FloatRect m_cardRect;

    std::function<void(int)> onSelectLevel;
    std::function<void()> onBack;
};
