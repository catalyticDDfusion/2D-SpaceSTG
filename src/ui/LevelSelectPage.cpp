#include "LevelSelectPage.h"
#include "Utility.h"
#include "layout/DefaultLayout.h"
#include "../levels/LevelDef.h"

using namespace HUDLayout;

LevelSelectPage::LevelSelectPage()
{
    // 标题
    titleText.setText("SELECT LEVEL");
    titleText.setCharacterSize(FONT_SIZE_TITLE);
    titleText.setColor(sf::Color(220, 220, 255, 255));

    // 关卡按钮：数量 = 关卡表条目数（表是静态数据，构造时一次性生成，运行期不再变）
    const std::vector<Levels::LevelDef>& levels = Levels::allLevels();
    levelButtons.reserve(levels.size());
    for (const Levels::LevelDef& lv : levels) {
        Button b;
        b.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
        b.setText(lv.name);
        b.setColors(
            sf::Color(40, 80, 40, 200),
            sf::Color(60, 120, 60, 220),
            sf::Color(20, 40, 20, 240)
        );
        levelButtons.push_back(std::move(b));
    }

    // 返回按钮
    returnButton.setSize(sf::Vector2f(MENU_BTN_W, MENU_BTN_H));
    returnButton.setText("Return");
    returnButton.setColors(
        sf::Color(80, 40, 40, 200),
        sf::Color(140, 60, 60, 220),
        sf::Color(50, 20, 20, 240)
    );

    // 半透明黑色背景
    backgroundDim.setFillColor(sf::Color(0, 0, 0, 180));
}

void LevelSelectPage::setOnSelectLevel(std::function<void(int)> callback) {
    onSelectLevel = std::move(callback);
    // 回调绑 this + 关卡 id 按值捕获：捕获的是 id（标识符）而不是下标，更不是
    // 指向容器元素的指针 —— 容器重分配也不会悬垂（照 ArmorEditor 动态按钮的做法）。
    for (std::size_t i = 0; i < levelButtons.size(); ++i) {
        const int levelId = Levels::allLevels()[i].id;
        levelButtons[i].setCallback([this, levelId]() {
            if (onSelectLevel) onSelectLevel(levelId);
        });
    }
}

void LevelSelectPage::setOnBack(std::function<void()> callback) {
    onBack = std::move(callback);
    returnButton.setCallback([this]() {
        if (onBack) onBack();
    });
}

void LevelSelectPage::layoutForWindow(const sf::RenderWindow& window) {
    // 使用真实窗口尺寸（全窗 default view，UI 坐标 = 窗口像素）
    sf::Vector2u winSize = window.getSize();
    float cx = static_cast<float>(winSize.x) / 2.f;
    float cy = static_cast<float>(winSize.y) / 2.f;

    // 标题在窗口上半部分
    titleText.setCentered(sf::Vector2f(cx, cy + MENU_TITLE_DY));

    // 背景覆盖全窗口
    backgroundDim.setSize(sf::Vector2f(static_cast<float>(winSize.x),
                                        static_cast<float>(winSize.y)));

    // 按钮垂直排列（间距 MENU_BTN_DY）：关卡纵排，Return 紧随最后一关之后
    // —— 随关卡数自适应，避免写死偏移在关卡变多时与关卡按钮重叠。
    const float bx = cx - MENU_BTN_W / 2.f;
    float y = cy - 135.f;
    for (Button& b : levelButtons) {
        b.setPosition(sf::Vector2f(bx, y));
        y += MENU_BTN_DY;
    }
    returnButton.setPosition(sf::Vector2f(bx, y));
}

void LevelSelectPage::onEnter() {}
void LevelSelectPage::onExit()  {}

void LevelSelectPage::handleEvent(const sf::Event& event, sf::RenderWindow& window) {
    for (Button& b : levelButtons)
        b.handleEvent(event, window);
    returnButton.handleEvent(event, window);
}

void LevelSelectPage::update(float deltaTime) {
    (void)deltaTime;
}

void LevelSelectPage::render(sf::RenderWindow& window) {
    window.draw(backgroundDim);
    titleText.draw(window);
    for (Button& b : levelButtons)
        b.render(window);
    returnButton.render(window);
    mouseCrosshair.drawAt(window, 1.f);
}
