#include "Game.h"
#include "PlayingState.h"
#include "MainMenuState.h"
#include "LevelSelectState.h"
#include "BriefingState.h"
#include "PausedState.h"
#include "SettingsState.h"
#include "EditorState.h"
#include "EditorMenuState.h"
#include "GameSettings.h"
#include "TimeScale.h"
#include "core/audio/music.h"
#include "Utility.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <imm.h>
#endif

// [TEST] 图标测试绘制（定义在 main.cpp）
void drawIconTest(sf::RenderWindow& window);

// ============================================================
// 构造
// ============================================================

Game::Game(sf::RenderWindow& window)
    : m_window(window)
{
    initStateMachine();
}

Game::~Game() = default;


// 创建主菜单状态并接好全部回调
void Game::buildMainMenu(StateMachine& fsm, sf::RenderWindow& window) {
    auto mainMenu = std::make_unique<MainMenuState>();
    mainMenu->setWindow(&window);
    mainMenu->setOnStartGame([&fsm, &window]() {
        auto levelSelect = std::make_unique<LevelSelectState>();
        levelSelect->setWindow(&window);
        levelSelect->setOnBack([&fsm]() { fsm.pop(); });   // 选关 Esc/Return → 回主菜单

        auto enterLevel = [&fsm, &window](int levelId) {
            fsm.clear();
            auto playing = std::make_unique<PlayingState>();
            playing->setWindow(&window);
            playing->setLevelId(levelId);   // 在 push(延迟执行) 前设置：对象已构造

            // ── Playing 的导航接线 ──
            playing->setOnPause([&fsm, &window]() {
                auto paused = std::make_unique<PausedState>();
                paused->setOnResume([&fsm]() { fsm.pop(); });   // Paused → Playing
                paused->setOnReturnToMenu([&fsm, &window]() {
                    fsm.pop();   // Paused
                    fsm.pop();   // Playing
                    Game::buildMainMenu(fsm, window);   // 复用 Game 的装配（含 Ship Editor）
                });
                paused->layoutForWindow(window);
                fsm.push(std::move(paused));
            });
            playing->setOnQuitToMenu([&fsm, &window]() {
                fsm.pop();       // Playing
                Game::buildMainMenu(fsm, window);
            });

            fsm.push(std::move(playing));
        };

        levelSelect->setOnSelectLevel([&fsm, &window, enterLevel](int levelId) {
            auto briefing = std::make_unique<BriefingState>();
            briefing->setWindow(&window);
            briefing->setLevelId(levelId);   // 在 push(延迟执行) 前设置：对象已构造
            briefing->setOnBack([&fsm]() { fsm.pop(); });   // 简报 Back/Esc → 回选关页
            briefing->setOnContinue([enterLevel, levelId]() { enterLevel(levelId); });
            fsm.push(std::move(briefing));
        });
        fsm.push(std::move(levelSelect));
    });
    mainMenu->setOnSettings([&fsm, &window]() {
        auto settings = std::make_unique<SettingsState>();
        settings->layoutForWindow(window);
        settings->setOnBack([&fsm]() { fsm.pop(); });
        fsm.push(std::move(settings));
    });
    mainMenu->setOnEditor([&fsm, &window]() {
        // ★ 主菜单入口的开关在 MainMenuPage.cpp 的 ENABLE_SHIP_EDITOR_UI；
        //   为 0 时该入口不出现。此处接线在入口启用时使用。
        auto editorMenu = std::make_unique<EditorMenuState>();
        editorMenu->setWindow(&window);
        editorMenu->setOnBack([&fsm]() { fsm.pop(); });
        auto pushEditor = [&fsm, &window](EditorKind kind) {
            auto editor = std::make_unique<EditorState>();
            editor->setKind(kind);
            editor->layoutForWindow(window);
            editor->setOnBack([&fsm]() { fsm.pop(); });
            fsm.push(std::move(editor));
        };
        editorMenu->setOnShip([pushEditor]() { pushEditor(EditorKind::Ship); });
        editorMenu->setOnModule([pushEditor]() { pushEditor(EditorKind::Module); });
        fsm.push(std::move(editorMenu));
    });
    mainMenu->setOnExitGame([&window]() { window.close(); });
    fsm.replace(std::move(mainMenu));
}

void Game::buildMainMenu() {
    buildMainMenu(m_fsm, m_window);
}

void Game::initStateMachine() {
    GameSettings::getInstance().load("data/settings.txt");

    buildMainMenu();

    MusicPlayer& bgm = MusicPlayer::getInstance();
    bgm.setEnabled(GameSettings::getInstance().musicEnabled());
    bgm.play("assets/bgm.ogg", true);
    applyAudioVolumes();   // BGM / SFX 音量（用户设置）
}


void Game::run() {
    bool inputModeInitialized = false;
    bool firstFramePresented = false;
    sf::Clock inputModeDelayClock;
#ifdef _WIN32
    constexpr float kInputModeStartupDelay_s = 0.5f;   // 等系统首次激活窗口的输入法状态稳定
    // 只在启动完成后把当前中文输入法置为英文模式；不改键盘布局，之后可继续用 Shift 切换。
    auto tryUseEnglishInputMode = [this]() {
        const HWND hwnd = static_cast<HWND>(m_window.getNativeHandle());
        HIMC context = ImmGetContext(hwnd);
        if (!context) return false;
        ImmSetOpenStatus(context, FALSE);
        ImmSetConversionStatus(context, IME_CMODE_ALPHANUMERIC, IME_CMODE_SYMBOL);
        ImmReleaseContext(hwnd, context);
        return true;
    };
#endif
    while (m_window.isOpen()) {
        while (const std::optional event = m_window.pollEvent()) {
            if (event->is<sf::Event::Closed>()) {
                m_window.close();
                return;
            }
            // ★ 失焦：除「恢复焦点 / 窗口尺寸」外一律不投递（否则后台按键仍会打到状态机）
            if (!m_window.hasFocus() && !event->is<sf::Event::FocusGained>()
                && !event->is<sf::Event::Resized>())
                continue;
            m_fsm.handleEvent(*event, m_window);
        }
#ifdef _WIN32
        if (!inputModeInitialized && firstFramePresented && m_window.hasFocus()
            && inputModeDelayClock.getElapsedTime().asSeconds() >= kInputModeStartupDelay_s)
            inputModeInitialized = tryUseEnglishInputMode();
#endif

        float deltaTime = m_clock.getElapsedTime().asSeconds();
        if (deltaTime > 0.1f) deltaTime = 0.1f;  // 失焦保护
        m_clock.restart();

        // ---- 时间加速：整数子步快进 ----
        const int steps = TimeScale::getInstance().steps();
        if (steps <= 1) {
            m_fsm.update(deltaTime);

            m_window.clear();
            m_fsm.render(m_window);
            drawIconTest(m_window);   // [TEST] 图标测试
            m_window.display();

            // ---- 运动学推进（本 tick 末尾）----
            // ★ 顺序即契约：update 算力 + render 画完【本 tick 的状态】之后，才推进位姿。
            m_fsm.updateKinematics(deltaTime);
        } else {
            for (int i = 0; i < steps; ++i) {
                m_fsm.update(deltaTime);
                m_fsm.updateKinematics(deltaTime);
            }
            m_window.clear();
            m_fsm.render(m_window);
            drawIconTest(m_window);   // [TEST] 图标测试
            m_window.display();
        }
#ifdef _WIN32
        if (!firstFramePresented) {
            firstFramePresented = true;
            inputModeDelayClock.restart();
        }
#endif
    }
}
