#include "Game.h"
#include "core/GameSettings.h"
#include "core/Icon.h"      // [TEST] 图标测试绘制
#include "core/Palette.h"   // 配色引导（非 GCC 回退用）
#include "core/RedNoise.h"   // 引擎推力音：程序生成红噪声（不走 assets/thrust.ogg）
#include "world/music.h"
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

// ============================================================
// CLI 帮助（-h / --help）
// ============================================================
// 在创建窗口前打印玩法说明并退出。
// ★ 内容以实际输入代码为准，不要抄 README（README 操控表已过时）：
//   船体旋转/推进  → src/cmd/PlayerCmd.cpp（buildRotationCmd/buildThrustCmd）
//   开火/锁定/缩放/暂停/线框 → src/states/PlayingState.cpp（handleEvent）
//   反应堆模式     → 左上 REACTOR 栏位内的模式列（非键盘）
// 改动键位时，本函数与上述文件需同步。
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
      "  鼠标左键        按住开火；单击可锁定光标下的敌舰\n"
      "  鼠标滚轮        缩放视野\n"
      "\n"
      "武器:\n"
      "  C               对舰导弹批次（锁定最近敌人）\n"
      "  V               发射核拦截弹\n"
      "  空格            引爆己方驾束核弹（当前位置空爆）\n"
      "\n"
      "系统:\n"
      "  反应堆模式      在左上 REACTOR 栏位内点击档位切换\n"
      "  Esc             暂停\n"
      "  F9              切换舰船渲染 / 线框调试\n"
      "  鼠标右键        调试：在光标处生成一枚敌方核导弹\n",
      exeName, exeName);
}

} // namespace

// ============================================================
// [TEST] 图标测试：把锁 / 兜底符号画在窗口中心偏右下，供肉眼验收。
// ============================================================
void drawIconTest(sf::RenderWindow& window) {
  const sf::Vector2f winSize(static_cast<float>(window.getSize().x),
                             static_cast<float>(window.getSize().y));
  const sf::View saved = window.getView();
  window.setView(sf::View(sf::FloatRect({0.f, 0.f}, winSize)));   // 回到屏幕像素坐标

  const sf::Color color = Palette::alpha(Palette::WHITE, Palette::A_EMPH);
  const float x = winSize.x * 0.5f + 200.f;   // 中心偏右
  const float y = winSize.y * 0.5f + 120.f;   // 中心偏下

  UiIcon::draw(window, "boosted_intercepter", {x, y + 140.f}, color, 48.f);
  UiIcon::draw(window, "boosted_intercepter", {x + 50.f, y + 140.f}, color, 20.f);


  window.setView(saved);
}

int main(int argc, char **argv) {
#ifdef _WIN32
  // ★ 发布版不调用 AllocConsole()（那会在玩家双击运行时弹出一个黑色终端窗口）。
  //   改为【附着到父进程已有的控制台】：
  //     · 从 cmd / PowerShell 启动 → 附着成功，-h/--help 与 printf 诊断正常输出；
  //     · 双击启动（无父控制台）→ 附着失败，什么都不做，只剩游戏窗口。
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
  //   注意此时 layout 里的派生色已经完成静态初始化，只有 Palette 的直接别名会跟上；
  //   本项目用 MinGW(GCC) 构建，正常走 GameSettings.cpp 里的 ColorBootstrap。
  GameSettings::getInstance().load("data/settings.txt");
  Palette::applyUiColors();
#endif

  std::srand(static_cast<unsigned>(std::time(nullptr)));

  // 预载音效
  SoundEffectPlayer &sfx = SoundEffectPlayer::getInstance();
  sfx.loadSound("shoot", "assets/shoot.ogg");
  sfx.loadSound("hit", "assets/hit.ogg");
  sfx.loadSound("launch", "assets/launch.ogg");
  sfx.loadSound("ciws", "assets/ciws.ogg");
  sfx.loadSound("nuke", "assets/nuke.ogg");
  // ★ 引擎推力音使用程序生成的红噪声（1/f²），不加载 assets/thrust.ogg。
  //   算法与全部可调常数见 src/core/RedNoise.h。
  sfx.registerBuffer("thrust", RedNoise::makeBuffer());

  // ★ 窗口模式（设置项 window_mode，重启生效）：先读设置再建窗。
  //   Borderless        = 无边框全屏（桌面尺寸 + 无边框；Alt+F4 退出）
  //   BorderedMaximized = 边框全屏（桌面尺寸 + 标题栏，Windows 下再最大化为工作区）
  //   窗口尺寸变化已被各状态 layoutForWindow + Camera/模糊 RT 的 Resized 链覆盖。
  GameSettings& settings = GameSettings::getInstance();
  settings.load("data/settings.txt");
  const bool bordered = (settings.windowMode() == GameSettings::WindowMode::BorderedMaximized);

  sf::VideoMode mode = sf::VideoMode::getDesktopMode();
  if (mode.size.x == 0 || mode.size.y == 0)
    mode = sf::VideoMode({1600, 1200});   // 取不到桌面尺寸 → 退回固定窗口
  sf::RenderWindow window(mode, "Space STG - Rocket Physics",
                          bordered ? sf::Style::Default : sf::Style::None);
#ifdef _WIN32
  // 边框模式：最大化到工作区。否则客户区=桌面高，标题栏会把窗口底部挤出屏幕。
  if (bordered)
    ShowWindow(static_cast<HWND>(window.getNativeHandle()), SW_MAXIMIZE);
#endif
  // ★ 垂直同步: 消除撕裂。切独显后帧要跨适配器拷给核显扫描输出, present 时刻相对
  //   扫描线自由漂移 → 出现水平错位接缝。sleep 限帧只知"距上次显示过了多久", 不知道
  //   扫描到哪一行, 治不了撕裂; 只有把 present 锁到垂直消隐才行。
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
