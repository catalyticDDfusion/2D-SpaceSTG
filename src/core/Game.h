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

private:
    sf::RenderWindow& m_window;
    StateMachine m_fsm;
    sf::Clock m_clock;

    // 初始化状态机（创建状态 + 连接回调）
    void initStateMachine();
    // 创建主菜单状态并接好全部回调（编辑器 Back 也要复用）
    void buildMainMenu();
    // 创建舰船编辑器（Back→主菜单，Test→PlayingState）
    void buildEditor();
};
