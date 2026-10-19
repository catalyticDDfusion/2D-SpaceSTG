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

    static void buildMainMenu(StateMachine& fsm, sf::RenderWindow& window);

private:
    sf::RenderWindow& m_window;
    StateMachine m_fsm;
    sf::Clock m_clock;

    void initStateMachine();
    void buildMainMenu();
};
