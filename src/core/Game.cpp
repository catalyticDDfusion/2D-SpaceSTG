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

        // 进入关卡：清空"主菜单 / 选关 / 简报"整栈后，Playing 作为根状态进入游戏。
        // 局部 lambda —— 按【值】拷贝给各回调；它捕获的是 Game 成员的引用（fsm / window 常驻），
        // 因此外层装配函数返回后依然有效。
        auto enterLevel = [&fsm, &window](int levelId) {
            fsm.clear();
            auto playing = std::make_unique<PlayingState>();
            playing->setWindow(&window);
            playing->setLevelId(levelId);   // 在 push(延迟执行) 前设置：对象已构造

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
        };

        // 关卡选择：选关 → 压入出击简报页（浮层；选关页留在栈里，Back/Esc pop 后原样恢复）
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
    applyAudioVolumes();   // BGM / SFX 音量（用户设置）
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
            // ★ 失焦：除「恢复焦点 / 窗口尺寸」外一律不投递（否则后台按键仍会打到状态机）
            if (!m_window.hasFocus() && !event->is<sf::Event::FocusGained>()
                && !event->is<sf::Event::Resized>())
                continue;
            m_fsm.handleEvent(*event, m_window);
        }

        // ---- 更新 ----
        float deltaTime = m_clock.getElapsedTime().asSeconds();
        if (deltaTime > 0.1f) deltaTime = 0.1f;  // 失焦保护
        m_clock.restart();

        // ---- 时间加速：整数子步快进 ----
        // ★ 每个子步仍用【真实帧 dt】→ 物理步长不变、稳定；只是每帧多算几步。
        //   渲染仍每帧一次。steps==1 时走原路径，保持"update→render→updateKinematics"
        //   的原始时序契约不变。
        const int steps = TimeScale::getInstance().steps();
        if (steps <= 1) {
            m_fsm.update(deltaTime);

            // ---- 渲染 ----
            m_window.clear();
            m_fsm.render(m_window);
            m_window.display();

            // ---- 运动学推进（本 tick 末尾）----
            // ★ 顺序即契约：update 算力 + render 画完【本 tick 的状态】之后，才推进位姿。
            //   于是本帧的物理与绘制读的是同一份状态，不存在“有的读本帧、有的读上帧”。
            m_fsm.updateKinematics(deltaTime);
        } else {
            // 快进：连续跑 steps 个完整 tick（不逐帧渲染），最后渲染一次。
            for (int i = 0; i < steps; ++i) {
                m_fsm.update(deltaTime);
                m_fsm.updateKinematics(deltaTime);
            }
            m_window.clear();
            m_fsm.render(m_window);
            m_window.display();
        }
    }
}
