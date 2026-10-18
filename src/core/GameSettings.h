#pragma once
#include <string>

// ============================================================
// GameSettings — 全局可配置项（单例，运行时读写 + 存盘）
// ============================================================
// 目前只有「视野随动偏移（相机 look-ahead）」一组；后续设置项在此扩展。
// 设置页负责编辑，游戏侧（PlayingState）只读。
// 存储格式：data/settings.txt，每行 key=value。
// ============================================================
class GameSettings {
public:
    static GameSettings& getInstance();

    GameSettings(const GameSettings&) = delete;
    GameSettings& operator=(const GameSettings&) = delete;

    // ── 视野随动（相机 look-ahead）──
    bool  cameraLookAheadEnabled()  const { return m_camLookEnabled; }
    float cameraLookAheadStrength() const { return m_camLookStrength; }   // 0..1
    void  setCameraLookAheadEnabled(bool on) { m_camLookEnabled = on; }
    void  setCameraLookAheadStrength(float s);   // 内部 clamp 到 [0,1]

    // ── 背景音乐总开关（默认开；关闭后重启仍保持关闭）──
    //   生效方式：设置页点击时立即写入 MusicPlayer::setEnabled()，存盘后开局再应用。
    bool  musicEnabled() const { return m_musicEnabled; }
    void  setMusicEnabled(bool on) { m_musicEnabled = on; }

    // ── 音量（0..1；1 = 现状基准音量）──
    //   生效方式：设置页拖动时立即调 applyAudioVolumes()（world/music.h），存盘后开局再应用。
    float musicVolume() const { return m_musicVolume; }
    float sfxVolume()   const { return m_sfxVolume; }
    void  setMusicVolume(float v);   // 内部 clamp 到 [0,1]
    void  setSfxVolume(float v);

    // ── 窗口模式（重启生效；main 建窗时读取）──
    //   Borderless        = 无边框全屏（桌面尺寸 + 无边框）
    //   BorderedMaximized = 边框全屏（桌面尺寸 + 标题栏，Windows 下再最大化为工作区）
    enum class WindowMode : int { Borderless = 0, BorderedMaximized = 1 };
    WindowMode windowMode() const { return m_windowMode; }
    void setWindowMode(WindowMode m) { m_windowMode = m; }

    // ── UI 配色（3 基础色 + 4 档 alpha；各分量 0..255）──
    //   生效方式：【启动时】写入 Palette（GameSettings.cpp 的 ColorBootstrap），
    //   设置页改完只存盘，重启后生效。
    int  uiColor(int i, int c) const { return m_uiColor[i][c]; }  // i:0..2 基础色，c:0..2 = R/G/B
    int  uiAlpha(int i)        const { return m_uiAlpha[i]; }      // i:0..3 alpha 档
    void setUiColor(int i, int c, int v);   // 内部 clamp 到 [0,255]
    void setUiAlpha(int i, int v);

    // ── 存盘 / 读盘 ──
    void load(const std::string& path);   // 记下路径并读取；文件不存在则保持默认
    void save() const;                    // 写回 m_path

private:
    GameSettings() = default;
    ~GameSettings() = default;

    std::string m_path = "data/settings.txt";
    bool  m_camLookEnabled  = true;    // 视野随动默认开启
    float m_camLookStrength = 0.40f;   // 默认强度 40%
    bool  m_musicEnabled    = true;    // 背景音乐默认开启
    float m_musicVolume     = 1.f;     // 背景音乐音量（1 = 基准）
    float m_sfxVolume       = 1.f;     // 游戏音效音量（1 = 基准）
    WindowMode m_windowMode = WindowMode::Borderless;   // 启动窗口模式（重启生效）

    // 默认配色 = 单色纸白 + 信号红 + 四档 alpha（settings.txt 缺键时用这些）
    //   0 = 主 ink（纸白），1 = 仪表 ink（同纸白），2 = 信号红
    int   m_uiColor[3][3] = {{ 237, 239, 242 },
                             { 237, 239, 242 },
                             { 255,  90,  78 }};
    int   m_uiAlpha[4]    = { 26, 66, 148, 238 }; // 背景级 / 浅色 / 中等 / 强调
};
