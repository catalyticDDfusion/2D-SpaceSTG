#pragma once

#include <SFML/Audio.hpp>
#include <string>
#include <unordered_map>
#include <vector>
#include <list>
#include <memory>

class SoundEffectPlayer {
public:
    static SoundEffectPlayer& getInstance();

    SoundEffectPlayer(const SoundEffectPlayer&) = delete;
    SoundEffectPlayer& operator=(const SoundEffectPlayer&) = delete;

    // 预加载音效，name 是调用 play 时使用的标识名
    bool loadSound(const std::string& name, const std::string& filepath);

    // 播放音效（非阻塞，允许多个同时播放）
    void play(const std::string& name, float volume = 100.f, float pitch = 1.f);

    // 每帧调用一次，清理已播放完毕的音效
    void update();

    // 设置所有音效的主音量 (0-100)
    void setMasterVolume(float volume);

    // 循环音效：返回句柄（>=0），失败返回 -1
    int playLooped(const std::string& name, float volume = 100.f, float pitch = 1.f);

    // 停止指定循环音效
    void stopLooped(int handle);

    void stopAllEffect();

private:
    SoundEffectPlayer() = default;
    ~SoundEffectPlayer() = default;

    std::unordered_map<std::string, sf::SoundBuffer> buffers_;

    // 用 list 存放，add/remove 不会令已有 sf::Sound 失效
    std::list<sf::Sound> activeSounds_;

    // 用 unique_ptr 堆分配，vector 扩容不会 move sf::Sound
    std::vector<std::unique_ptr<sf::Sound>> loopedSounds_;

    float masterVolume_ = 100.f;
};

class MusicPlayer {
public:
    static MusicPlayer& getInstance();

    MusicPlayer(const MusicPlayer&) = delete;
    MusicPlayer& operator=(const MusicPlayer&) = delete;

    void play(const std::string& filename, bool loop = true);
    void pause();
    void resume();
    void stop();
    void setVolume(float volume);
    void setLoop(bool loop);      // 接口名保持不变，内部调用 setLooping
    bool isPlaying() const;
    bool isPaused() const;
    bool isStopped() const;
    std::string getCurrentMusicName() const;

private:
    MusicPlayer() = default;
    ~MusicPlayer() = default;

    sf::Music music_;
    std::string currentFile_;
};
