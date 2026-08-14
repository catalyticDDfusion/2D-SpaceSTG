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

// 舰船编辑器：独立状态，测试时 replace 到 PlayingState（auto 判定玩家/敌舰）
void Game::buildEditor() {
    auto editor = std::make_unique<EditorState>();
    editor->setWindow(&m_window);
    editor->setOnBack([this]() { buildMainMenu(); });
    editor->setOnTest([this](ShipConfigIO::ShipDocument player,
                             ShipConfigIO::ShipDocument enemy) {
        auto playing = std::make_unique<PlayingState>(std::move(player), std::move(enemy));
        playing->setWindow(&m_window);
        m_fsm.replace(std::move(playing));
    });
    m_fsm.replace(std::move(editor));
}

// 创建主菜单状态并接好全部回调
void Game::buildMainMenu() {
    auto mainMenu = std::make_unique<MainMenuState>();
    mainMenu->setWindow(&m_window);
    mainMenu->setOnStartGame([this]() {
        auto playing = std::make_unique<PlayingState>();
        playing->setWindow(&m_window);
        m_fsm.replace(std::move(playing));
    });
    mainMenu->setOnSettings([this]() {
        auto settings = std::make_unique<SettingsState>();
        settings->layoutForWindow(m_window);
        settings->setOnBack([this]() {
            m_fsm.pop();
        });
        m_fsm.push(std::move(settings));
    });
    mainMenu->setOnExitGame([this]() {
        m_window.close();
    });
    mainMenu->setOnEditor([this]() { buildEditor(); });
    m_fsm.replace(std::move(mainMenu));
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
