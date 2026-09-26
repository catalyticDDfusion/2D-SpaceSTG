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
        // Start Game → 关卡选择(压栈) → 选关 → 出击页(浮层) → 清栈进 Playing。
        // 出击页 = 进游戏前的配置宿主：Continue / Enter 进入关卡，Back / Esc 回选关页。
        // Return / Esc 由各状态 onBack 处理：pop 回上一层。
        auto levelSelect = std::make_unique<LevelSelectState>();
        levelSelect->setWindow(&window);
        levelSelect->setOnBack([&fsm]() { fsm.pop(); });   // 选关 Esc/Return → 回主菜单

        // 关卡选择：选关 → 压入出击简报页（浮层；选关页留在栈里，Back/Esc pop 后原样恢复）
        levelSelect->setOnSelectLevel([&fsm, &window](int levelId) {
            auto briefing = std::make_unique<BriefingState>();
            briefing->setWindow(&window);
            briefing->setLevelId(levelId);   // 在 push(延迟执行) 前设置：对象已构造
            briefing->setOnBack([&fsm]() { fsm.pop(); });   // 简报 Back/Esc → 回选关页
            // 出击 → 进关卡。与命令行 --level 共用 Game::enterLevel 同一份装配（见下）。
            briefing->setOnContinue([&fsm, &window, levelId]() {
                Game::enterLevel(fsm, window, levelId, /*forceHotStart=*/false);
            });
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
        // ★ 主菜单入口的开关在 MainMenuPage.cpp 的 ENABLE_SHIP_EDITOR_UI（发布版 = 0，
        //   该项不出现在转盘里）。此处接线保留：改回 1 即恢复入口，无需重写这段。
        // Editor → 编辑器选择页(压栈) → Ship/Module → 编辑器(压栈)。
        // 返回：编辑器的 Back / Esc pop 回选择页；选择页的 Return / Esc pop 回主菜单。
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

// ============================================================
// 进入关卡 —— 菜单路径与命令行路径共用的唯一装配点
// ============================================================
// 从 buildMainMenu 里的局部 lambda 提升为静态成员：命令行 --level 需要同一份
// 装配（清栈 + PlayingState + 导航回调），否则 CLI 得把这段接线抄一遍。

void Game::enterLevel(StateMachine& fsm, sf::RenderWindow& window,
                      int levelId, bool forceHotStart) {
    // 清空"主菜单 / 选关 / 简报"整栈后，Playing 作为根状态进入游戏。
    fsm.clear();
    auto playing = std::make_unique<PlayingState>();
    playing->setWindow(&window);
    playing->setLevelId(levelId);              // 在 push(延迟执行) 前设置：对象已构造
    playing->setForceHotStart(forceHotStart);

    // ── Playing 的导航接线 ──
    // ★ Playing 自己不认识 StateMachine / Game / PausedState，只上报"想暂停 /
    //   想回主菜单"，怎么切栈在这里决定 —— 与主菜单、选关、编辑器同一套模式。
    //   回调引用捕获常驻的 fsm/window（Game 成员，生命周期 > 状态机栈内容），
    //   因此"pop 会销毁 Playing"波及不到回调本身。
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
}

void Game::startLevel(int levelId, bool forceHotStart) {
    enterLevel(m_fsm, m_window, levelId, forceHotStart);
}

void Game::initStateMachine() {
    // 载入持久化设置（运行时 cwd = build/，故路径为 data/settings.txt）
    GameSettings::getInstance().load("data/settings.txt");

    buildMainMenu();

    // 启动背景音乐
    // ★ 先按持久化设置决定是否出声：音乐开关关掉并存盘后，下次启动仍保持静音
    //   （门控在 MusicPlayer 内部，故 main.cpp 里那次 play() 也不会出声）
    MusicPlayer& bgm = MusicPlayer::getInstance();
    bgm.setEnabled(GameSettings::getInstance().musicEnabled());
    bgm.play("assets/bgm.ogg", true);
    bgm.setVolume(10.f);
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

        // ---- 运动学推进（本 tick 末尾）----
        // ★ 顺序即契约：update 算力 + render 画完【本 tick 的状态】之后，才推进位姿。
        //   于是本帧的物理与绘制读的是同一份状态，不存在“有的读本帧、有的读上帧”。
        m_fsm.updateKinematics(deltaTime);
    }
}
