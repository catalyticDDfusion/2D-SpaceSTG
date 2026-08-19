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

    // 创建主菜单状态并接好全部回调（静态：启动与"暂停→回到主菜单"共用同一份装配，
    // 保证所有按钮——含 Ship Editor——两处都接线一致）
    static void buildMainMenu(StateMachine& fsm, sf::RenderWindow& window);

private:
    sf::RenderWindow& m_window;
    StateMachine m_fsm;
    sf::Clock m_clock;

    // 初始化状态机（创建状态 + 连接回调）
    void initStateMachine();
    // 基于本对象常驻的 m_fsm / m_window 装配主菜单（initStateMachine 用，转发给静态版）
    void buildMainMenu();
};
