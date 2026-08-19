#include "Game.h"
#include "PlayingState.h"
#include "MainMenuState.h"
#include "PausedState.h"
#include "SettingsState.h"
#include "EditorState.h"
#include "../world/music.h"
#include "Utility.h"

// ============================================================
// 构造
// ============================================================

Game::Game(sf::RenderWindow& window)
    : m_window(window)
{
    initStateMachine();
}

Game::~Game() = default;

// ============================================================
// 状态机初始化
// ============================================================

// 创建主菜单状态并接好全部回调（静态：主菜单启动与"暂停→回到主菜单"共用这份装配，
// 避免两处各自手写接线导致遗漏（如 Ship Editor 按钮）。回调引用捕获常驻的
// StateMachine 与 RenderWindow —— 它们都是 Game 的成员，生命周期 > 状态机栈内容。）
void Game::buildMainMenu(StateMachine& fsm, sf::RenderWindow& window) {
    auto mainMenu = std::make_unique<MainMenuState>();
    mainMenu->setWindow(&window);
    mainMenu->setOnStartGame([&fsm, &window]() {
        auto playing = std::make_unique<PlayingState>();
        playing->setWindow(&window);
        fsm.replace(std::move(playing));
    });
    mainMenu->setOnSettings([&fsm, &window]() {
        auto settings = std::make_unique<SettingsState>();
        settings->layoutForWindow(window);
        settings->setOnBack([&fsm]() { fsm.pop(); });
        fsm.push(std::move(settings));
    });
    mainMenu->setOnEditor([&fsm, &window]() {
        auto editor = std::make_unique<EditorState>();
        editor->layoutForWindow(window);
        editor->setOnBack([&fsm]() { fsm.pop(); });
        fsm.push(std::move(editor));
    });
    mainMenu->setOnExitGame([&window]() { window.close(); });
    fsm.replace(std::move(mainMenu));
}

void Game::buildMainMenu() {
    buildMainMenu(m_fsm, m_window);
}

void Game::initStateMachine() {
    buildMainMenu();

    // 启动背景音乐
    MusicPlayer::getInstance().play("assets/bgm.ogg", true);
    MusicPlayer::getInstance().setVolume(10.f);
}

// ============================================================
// 主循环
// ============================================================

void Game::run() {
    while (m_window.isOpen()) {
        // ---- 事件 ----
        while (const std::optional event = m_window.pollEvent()) {
            if (event->is<sf::Event::Closed>()) {
                m_window.close();
                return;
            }
            m_fsm.handleEvent(*event, m_window);
        }

        // ---- 更新 ----
        float deltaTime = m_clock.getElapsedTime().asSeconds();
        if (deltaTime > 0.1f) deltaTime = 0.1f;  // 失焦保护
        m_clock.restart();
        m_fsm.update(deltaTime);

        // ---- 渲染 ----
        m_window.clear();
        m_fsm.render(m_window);
        m_window.display();
    }
}
