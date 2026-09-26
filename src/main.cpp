#include "Game.h"
#include "cmd/ClickScript.h"
#include "core/RedNoise.h"
#include "levels/LevelDef.h"
#include "world/music.h"
#include <SFML/Graphics.hpp>
#include <SFML/Window.hpp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

// Win32 API：用于“附着父进程控制台”（发布版不再 AllocConsole，见 main() 顶部说明）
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
//   反应堆模式     → src/ui/ReactorTelegraph.cpp（右上角车钟扇弧，非键盘）
// 改动键位时，本函数与上述文件需同步。
namespace {

// --click 缺省触发时刻：关卡开始后多少秒（留足 initWorld 与首帧渲染的时间）
constexpr float kClickDefaultSec = 1.0f;

void printHelp(const char *exeName) {
  std::printf(
      "Space STG - 2D 太空射击游戏（刚体物理模拟）\n"
      "\n"
      "用法:\n"
      "  %s              启动游戏\n"
      "  %s -h | --help  显示本帮助并退出\n"
      "\n"
      "测试场景注入（命令行）:\n"
      "  --level <id>    直接进入指定关卡，跳过主菜单 / 选关 / 简报\n"
      "  --hotstart      配合 --level：无视关卡表强制反应堆热启\n"
      "  --list-levels   列出全部关卡 id 后退出\n"
      "  --click X,Y[@秒] 合成一次左键点击（窗口像素；可重复给，组成点击脚本）\n"
      "                  用于自动化验证 HUD 交互——本机 Wayland 下 xdotool 注入无效\n"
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
      "  反应堆模式      点击右上角车钟扇弧切换档位\n"
      "  Esc             暂停\n"
      "  F9              切换舰船渲染 / 线框调试\n"
      "  鼠标右键        调试：在光标处生成一枚敌方核导弹\n",
      exeName, exeName);
}

// 列出全部关卡（--list-levels 用）：id 即 --level 的取值。
// 走 Levels::allLevels() 同一张表，避免"帮助里写死 id 表"与关卡表脱节。
void printLevels() {
  std::printf("可用关卡（--level 取这里的 id）:\n");
  for (const Levels::LevelDef &lv : Levels::allLevels())
    std::printf("  %d  %s\n", lv.id, lv.name);
}

} // namespace

int main(int argc, char **argv) {
#ifdef _WIN32
  // ★ 发布：不再 AllocConsole()（那会在玩家双击运行时弹出一个黑色终端窗口）。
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

  // ── CLI 解析 ──
  // 全部在创建窗口 / 初始化音频【之前】完成，故 --help / --list-levels 不会弹窗。
  int cliLevel = 0;            // 0 = 不进关卡，走正常主菜单流程
  bool cliHotStart = false;
  for (int i = 1; i < argc; ++i) {
    const char *a = argv[i];
    if (std::strcmp(a, "-h") == 0 || std::strcmp(a, "--help") == 0) {
      printHelp(argv[0]);
      return 0;
    }
    if (std::strcmp(a, "--list-levels") == 0) {
      printLevels();
      return 0;
    }
    if (std::strcmp(a, "--hotstart") == 0) {
      cliHotStart = true;
      continue;
    }
    if (std::strcmp(a, "--level") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "--level 后面需要一个关卡 id（用 --list-levels 查看）\n");
        return 2;
      }
      cliLevel = std::atoi(argv[++i]);
      continue;
    }
    if (std::strcmp(a, "--click") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "--click 需要 X,Y 或 X,Y@秒\n");
        return 2;
      }
      const char *spec = argv[++i];
      // 可选的 @秒（缺省 kClickDefaultSec）：脚本时间从 PlayingState 首次 update 起算
      float atSec = kClickDefaultSec;
      if (const char *at = std::strchr(spec, '@'))
        atSec = static_cast<float>(std::atof(at + 1));
      int cx = 0, cy = 0;
      if (std::sscanf(spec, "%d,%d", &cx, &cy) != 2) {
        std::fprintf(stderr, "--click 格式应为 X,Y 或 X,Y@秒（收到 %s）\n", spec);
        return 2;
      }
      ClickScript::getInstance().add(sf::Vector2i(cx, cy), atSec);
      continue;
    }
    // ★ 只对【双横线】的未知参数报错（那是本程序自己的旗标命名空间）；
    //   单横线的外来参数（如 macOS Finder 附加的 -psn_...）静默忽略，
    //   保持改造前"忽略无法识别的参数"的宽容行为。
    if (a[0] == '-' && a[1] == '-') {
      std::fprintf(stderr, "未知参数: %s（用 -h 查看用法）\n", a);
      return 2;
    }
  }

  // --level 提前校验：id 查不到就直接报错，不然进去是空场、很难判断哪里错了
  if (cliLevel != 0 && Levels::findLevel(cliLevel) == nullptr) {
    std::fprintf(stderr, "没有 id = %d 的关卡（用 --list-levels 查看）\n", cliLevel);
    return 2;
  }

  // 初始化随机数种子
  std::srand(static_cast<unsigned>(std::time(nullptr)));

  // 预载音效
  SoundEffectPlayer &sfx = SoundEffectPlayer::getInstance();
  sfx.loadSound("shoot", "assets/shoot.ogg");
  sfx.loadSound("hit", "assets/hit.ogg");
  sfx.loadSound("launch", "assets/launch.ogg");
  sfx.loadSound("ciws", "assets/ciws.ogg");
  sfx.loadSound("nuke", "assets/nuke.ogg");
  // ★ 【暂时】引擎推力音改为程序生成的红噪声（1/f²），不再加载 assets/thrust.ogg。
  //   算法与全部可调常数见 src/core/RedNoise.h。
  //   要恢复原采样音效：把本行换回 sfx.loadSound("thrust", "assets/thrust.ogg");
  sfx.registerBuffer("thrust", RedNoise::makeBuffer());

  sf::RenderWindow window(sf::VideoMode({1600, 1200}), "Space STG - Rocket Physics");
  // ★ 垂直同步: 消除撕裂。切独显后帧要跨适配器拷给核显扫描输出, present 时刻相对
  //   扫描线自由漂移 → 出现水平错位接缝。sleep 限帧只知"距上次显示过了多久", 不知道
  //   扫描到哪一行, 治不了撕裂; 只有把 present 锁到垂直消隐才行。
  //   SFML 文档明确要求 setVerticalSyncEnabled 与 setFramerateLimit 不要同时用
  //   (两者都限帧, 叠加会让 sleep 和 vsync 互相拖累), 故此处替换掉原来的 120 限帧。
  window.setVerticalSyncEnabled(true);
  window.setMouseCursorVisible(false);

  auto &bgm = MusicPlayer::getInstance();
  bgm.play("assets/bgm.ogg", true);
  bgm.setVolume(10.f);

  Game game(window);

  // 命令行注入测试场景：直接进关，跳过主菜单 / 选关 / 简报。
  // ★ 必须放在 run() 之前调用 —— enterLevel 会清掉构造时建好的主菜单栈。
  if (cliLevel != 0) game.startLevel(cliLevel, cliHotStart);

  game.run();

  return 0;
}
