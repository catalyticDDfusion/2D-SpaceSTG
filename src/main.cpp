#include <SFML/Graphics.hpp>
#include <SFML/Window.hpp>
#include <cstdlib>
#include <ctime>
#include "Game.h"
#include "world/music.h"

// ==== [TEST] 分配控制台查看 printf 输出 发布前删除 ====
#ifdef _WIN32
#include <windows.h>
#include <cstdio>
#endif
// ==== [TEST END] ====

// ============================================================
// 强制使用独立显卡 (NVIDIA Optimus / AMD PowerXpress)
// ============================================================
// 混合输出笔记本默认把 OpenGL 进程丢给核显。两家驱动会在创建 GL 上下文时
// 扫描「进程主模块的导出表」里这两个符号，值非 0 → 本进程放到独显上渲染。
//   值 1 是驱动规定的固定魔数，不要改。
// 注意: 这两个符号必须是 C 链接 + 全局 + 导出，是驱动与进程之间的 ABI 约定，
//      不是应用状态，因此不套用本项目的面向对象约定。
// 类型: 驱动文档写的是 DWORD；Windows 为 LLP64，unsigned long 即 4 字节，同型。
//      这里刻意不用 <windows.h> 的 DWORD，以免依赖上面那段 [TEST] 的 include。
// 本机为 AMD 核显 + NVIDIA 独显，故生效的是 NvOptimusEnablement；
// AMD 那个是给「AMD 核显 + AMD 独显」机型用的，在此无害。
// ============================================================
#ifdef _WIN32
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement                  = 0x00000001UL;
    __declspec(dllexport) unsigned long AmdPowerXpressRequestHighPerformance = 1UL;
}
#endif

int main() {
    // ==== [TEST] ====
#ifdef _WIN32
    AllocConsole();
    FILE* fp;
    freopen_s(&fp, "CONOUT$", "w", stdout);
    freopen_s(&fp, "CONOUT$", "w", stderr);
#endif
    // ==== [TEST END] ====

    // 初始化随机数种子
    std::srand(static_cast<unsigned>(std::time(nullptr)));

    // 预载音效
    SoundEffectPlayer& sfx = SoundEffectPlayer::getInstance();
    sfx.loadSound("shoot",  "assets/shoot.ogg");
    sfx.loadSound("hit",    "assets/hit.ogg");
    sfx.loadSound("launch", "assets/launch.ogg");
    sfx.loadSound("ciws",   "assets/ciws.ogg");
    sfx.loadSound("nuke",   "assets/nuke.ogg");
    sfx.loadSound("thrust", "assets/thrust.ogg");

    sf::RenderWindow window(sf::VideoMode({1600, 1200}), "Space STG - Rocket Physics");
    // ★ 垂直同步: 消除撕裂。切独显后帧要跨适配器拷给核显扫描输出, present 时刻相对
    //   扫描线自由漂移 → 出现水平错位接缝。sleep 限帧只知"距上次显示过了多久", 不知道
    //   扫描到哪一行, 治不了撕裂; 只有把 present 锁到垂直消隐才行。
    //   SFML 文档明确要求 setVerticalSyncEnabled 与 setFramerateLimit 不要同时用
    //   (两者都限帧, 叠加会让 sleep 和 vsync 互相拖累), 故此处替换掉原来的 120 限帧。
    // ★ 副作用: dt 由 1/120 变为 1/刷新率(见 Game.cpp:114)。
    //   60Hz → 16.7ms (物理更省); 120Hz → 8.33ms (与原来相同); 165/240Hz → 更小 (物理更费)。
    window.setVerticalSyncEnabled(true);
    window.setMouseCursorVisible(false);

    auto& bgm = MusicPlayer::getInstance();
    bgm.play("assets/bgm.ogg", true);
    bgm.setVolume(10.f);

    Game game(window);
    game.run();

    return 0;
}