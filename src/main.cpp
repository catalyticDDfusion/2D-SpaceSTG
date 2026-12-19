#include "app/Game.h"
#include "core/GameSettings.h"
#include "core/Palette.h"   // 配色引导（非 GCC 回退用）
#include "core/RedNoise.h"   // 引擎推力音：程序生成红噪声（不走 assets/thrust.ogg）
#include "core/audio/CiwsSound.h"   // CIWS 近防炮：程序生成单发炮声
#include "core/audio/MissileWarningSound.h"   // 来袭告警 beep：程序生成
#include "core/audio/music.h"
#include "core/audio/UiSound.h"   // 界面点击 / 切换音
#include <SFML/Graphics.hpp>
#include <SFML/Window.hpp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

// Win32 API：用于“附着父进程控制台”（见 main() 顶部说明）
#ifdef _WIN32
#include <windows.h>
#endif

// ============================================================
// 强制使用独立显卡 (NVIDIA Optimus / AMD PowerXpress)
// ============================================================
//   值 1 是驱动规定的固定魔数，不要改。
// 注意: 这两个符号必须是 C 链接 + 全局 + 导出，是驱动与进程之间的 ABI 约定，
//      不是应用状态，因此不套用本项目的面向对象约定。
// 类型: 驱动文档写的是 DWORD；Windows 为 LLP64，unsigned long 即 4 字节，同型。
// ============================================================
#ifdef _WIN32
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement                  = 0x00000001UL;
    __declspec(dllexport) unsigned long AmdPowerXpressRequestHighPerformance = 1UL;
}
#endif

// ============================================================
// CLI 帮助（-h / --help）
// ============================================================
// 在创建窗口前打印玩法说明并退出。
namespace {

void printHelp(const char *exeName) {
  std::printf(
      "Space STG - 2D 太空射击游戏（刚体物理模拟）\n"
      "\n"
      "用法:\n"
      "  %s              启动游戏\n"
      "  %s -h | --help  显示本帮助并退出\n"
      "\n"
      "运行前请确保当前目录下存在 assets/ 与 data/（编译产物在 build/，\n"
      "请先 cd build 再运行，否则资源与着色器会加载失败）。\n"
      "\n"
      "飞船操控:\n"
      "  Q / E           船体左转 / 右转（船头朝向由 Q/E 控制）\n"
      "  W               沿船头方向推进（松开即停推）\n"
      "  Z / X           油门增减\n"
      "  LShift / LCtrl  加力燃烧室增减\n"
      "  鼠标移动        炮塔指向鼠标（不改变船头朝向）\n"
      "  鼠标左键        按住开火\n"
      "  鼠标右键        锁定 / 解锁光标下的敌舰\n"
      "  鼠标滚轮        缩放视野（Tab 遥感期间同样可用）\n"
      "  按住 Tab        遥感瞄准；鼠标移动灵敏度 ×4；右键锁定画面中心最近敌舰\n"
      "  1 / 2 / 3       循环切换主炮 / 反舰弹 / 拦截弹首选弹药\n"
      "  LAlt / RAlt     循环切换主炮瞄准模式：手动 / 辅助 / 遥控\n"
      "\n"
      "武器:\n"
      "  C               发射对舰导弹\n"
      "  V               发射鼠标制导核弹\n"
      "  空格            引爆己方驾束核弹（当前位置空爆）\n"
      "\n"
      "系统:\n"
      "  反应堆模式      在左上 REACTOR 栏位内点击档位切换\n"
      "  Esc             暂停\n"
      "  F3              开关顶部性能统计条\n",
      exeName, exeName);
}

} // namespace

int main(int argc, char **argv) {
#ifdef _WIN32
  //   ★ 别裸删这段：exe 是 GUI 子系统（CMake 的 add_executable(... WIN32 ...)），
  //     没有附着时 GUI 进程的 stdio 是断开的 → 命令行 -h 会“什么都不打印”。
  if (AttachConsole(ATTACH_PARENT_PROCESS)) {
    FILE* fp = nullptr;
    freopen_s(&fp, "CONOUT$", "w", stdout);
    freopen_s(&fp, "CONOUT$", "w", stderr);
  }
#endif

  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "-h") == 0 ||
        std::strcmp(argv[i], "--help") == 0) {
      printHelp(argv[0]);
      return 0;
    }
  }

#ifndef __GNUC__
  // ★ 非 GCC 回退：没有 init_priority，只能在 main 最早期补一次“读设定 + 应用配色”。
  GameSettings::getInstance().load("data/settings.txt");
  Palette::applyUiColors();
#endif

  std::srand(static_cast<unsigned>(std::time(nullptr)));

  SoundEffectPlayer &sfx = SoundEffectPlayer::getInstance();
  sfx.loadSound("shoot", "assets/shoot.ogg");
  sfx.loadSound("hit", "assets/hit.ogg");
  sfx.loadSound("launch", "assets/launch.ogg");
  sfx.loadSound("nuke", "assets/nuke.ogg");
  // ★ 引擎推力音使用程序生成的红噪声（1/f²），不加载 assets/thrust.ogg。
  sfx.registerBuffer("thrust", RedNoise::makeBuffer());
  sfx.registerBuffer("ciws", CiwsSound::makeBuffer());
  sfx.registerBuffer("missile_warning", MissileWarningSound::makeBuffer());
  sfx.registerBuffer("ui_click", UiSound::makeClickBuffer());
  sfx.registerBuffer("ui_switch", UiSound::makeSwitchBuffer());

  // ★ 窗口模式（设置项 window_mode，重启生效）：先读设置再建窗。
  GameSettings& settings = GameSettings::getInstance();
  settings.load("data/settings.txt");
  const bool bordered = (settings.windowMode() == GameSettings::WindowMode::BorderedMaximized);

  sf::VideoMode mode = sf::VideoMode::getDesktopMode();
  if (mode.size.x == 0 || mode.size.y == 0)
    mode = sf::VideoMode({1600, 1200});   // 取不到桌面尺寸 → 退回固定窗口
  sf::RenderWindow window(mode, "spaceSTG",
                          bordered ? sf::Style::Default : sf::Style::None);
#ifdef _WIN32
  // 边框模式：最大化到工作区。
  if (bordered)
    ShowWindow(static_cast<HWND>(window.getNativeHandle()), SW_MAXIMIZE);
#endif
  // ★ 垂直同步: 消除撕裂。
  //   SFML 文档明确要求 setVerticalSyncEnabled 与 setFramerateLimit 不要同时用
  //   (两者都限帧, 叠加会让 sleep 和 vsync 互相拖累)，故只启用垂直同步。
  window.setVerticalSyncEnabled(true);
  window.setMouseCursorVisible(false);

  auto &bgm = MusicPlayer::getInstance();
  bgm.play("assets/bgm.ogg", true);
  applyAudioVolumes();

  Game game(window);
  game.run();

  return 0;
}
