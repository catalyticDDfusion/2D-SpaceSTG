#pragma once
#include <SFML/Graphics.hpp>
#include "StateMachine.h"

// ============================================================
// Game — 游戏外壳
// ============================================================
// 仅持有窗口引用 + 状态机 + 主循环。
// 所有游戏逻辑分布在各个 IGameState 子类中。
// ============================================================

class Game {
public:
    Game(sf::RenderWindow& window);
    ~Game();

    void run();

    // 从命令行直接进入某个测试场景（跳过主菜单 / 选关 / 简报）。
    // forceHotStart：无视关卡表强制反应堆热启（关卡表是 static const 不可回写，
    //                故覆盖住在 PlayingState，见 PlayingState::setForceHotStart）。
    void startLevel(int levelId, bool forceHotStart);

    // 创建主菜单状态并接好全部回调（静态：启动与"暂停→回到主菜单"共用同一份装配，
    // 保证所有按钮——含 Ship Editor——两处都接线一致）
    static void buildMainMenu(StateMachine& fsm, sf::RenderWindow& window);

private:
    sf::RenderWindow& m_window;
    StateMachine m_fsm;
    sf::Clock m_clock;

    // 进入关卡：清栈 → 造 PlayingState → 接导航回调 → 压栈。
    // 菜单路径（选关 → 简报 → 出击）与命令行路径共用这一份装配。
    static void enterLevel(StateMachine& fsm, sf::RenderWindow& window,
                           int levelId, bool forceHotStart);

    // 初始化状态机（创建状态 + 连接回调）
    void initStateMachine();
    // 基于本对象常驻的 m_fsm / m_window 装配主菜单（initStateMachine 用，转发给静态版）
    void buildMainMenu();
};
