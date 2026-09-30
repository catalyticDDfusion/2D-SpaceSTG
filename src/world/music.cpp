#include "music.h"
#include "../core/GameSettings.h"
#include <algorithm>
#include <utility>   // std::move（registerBuffer）

// ==================== SoundEffectPlayer ====================

SoundEffectPlayer& SoundEffectPlayer::getInstance() {
    static SoundEffectPlayer instance;
    return instance;
}

bool SoundEffectPlayer::loadSound(const std::string& name, const std::string& filepath) {
    sf::SoundBuffer buffer;
    if (!buffer.loadFromFile(filepath))
        return false;
    buffers_[name] = std::move(buffer);
    return true;
}

void SoundEffectPlayer::registerBuffer(const std::string& name, sf::SoundBuffer&& buffer) {
    buffers_[name] = std::move(buffer);
}

void SoundEffectPlayer::play(const std::string& name, float volume, float pitch) {
    auto it = buffers_.find(name);
    if (it == buffers_.end())
        return;

    // 清理已停止的音效
    activeSounds_.remove_if(
        [](const sf::Sound& s) { return s.getStatus() == sf::SoundSource::Status::Stopped; });

    // list 上 emplace_back 不会令已有元素的引用失效
    activeSounds_.emplace_back(it->second);
    sf::Sound& sound = activeSounds_.back();
    sound.setVolume(volume * masterVolume_ / 100.f);
    sound.setPitch(pitch);
    sound.play();
}

void SoundEffectPlayer::update() {
    activeSounds_.remove_if(
        [](const sf::Sound& s) { return s.getStatus() == sf::SoundSource::Status::Stopped; });
}

void SoundEffectPlayer::setMasterVolume(float volume) {
    masterVolume_ = volume;
}

int SoundEffectPlayer::playLooped(const std::string& name, float volume, float pitch) {
    auto it = buffers_.find(name);
    if (it == buffers_.end())
        return -1;
    // 清理已停止的 looped sound，并找空闲槽位
    int freeSlot = -1;
    for (size_t i = 0; i < loopedSounds_.size(); ++i) {
        if (loopedSounds_[i] && loopedSounds_[i]->getStatus() == sf::SoundSource::Status::Stopped) {
            freeSlot = static_cast<int>(i);
            break;
        }
    }

    auto soundPtr = std::make_unique<sf::Sound>(it->second);
    soundPtr->setVolume(volume * masterVolume_ / 100.f);
    soundPtr->setPitch(pitch);
    soundPtr->setLooping(true);
    soundPtr->play();

    if (freeSlot >= 0) {
        loopedSounds_[freeSlot] = std::move(soundPtr);
        return freeSlot;
    }

    loopedSounds_.push_back(std::move(soundPtr));
    return static_cast<int>(loopedSounds_.size()) - 1;
}

void SoundEffectPlayer::stopLooped(int handle) {
    if (handle >= 0 && handle < static_cast<int>(loopedSounds_.size())) {
        if (loopedSounds_[handle])
            loopedSounds_[handle]->stop();
    }
}

void SoundEffectPlayer::stopAllEffect() {
    for (auto& s : activeSounds_)
        s.stop();
    activeSounds_.clear();
    for (auto& s : loopedSounds_) {
        if (s)
            s->stop();
    }
    loopedSounds_.clear();
}

// ==================== MusicPlayer ====================

MusicPlayer& MusicPlayer::getInstance() {
    static MusicPlayer instance;
    return instance;
}

void MusicPlayer::play(const std::string& filename, bool loop) {
    m_loop = loop;   // 记住循环标志（总开关重新打开时按此恢复）

    // ★ 总开关关闭：不出声，但记住"请求过这个文件"，重新启用时自动恢复。
    //   这样启动流程 / 关卡流程里那些 play() 调用点在音乐关闭时都不会出声。
    if (!m_enabled) {
        currentFile_ = filename;
        if (music_.getStatus() != sf::SoundSource::Status::Stopped)
            music_.stop();
        return;
    }

    // 如果已在播放同一文件，直接返回
    if (currentFile_ == filename && !isStopped() && !isPaused())
        return;

    if (music_.getStatus() != sf::SoundSource::Status::Stopped)
        music_.stop();

    if (music_.openFromFile(filename)) {
        currentFile_ = filename;
        music_.setLooping(loop);   // SFML 3 中 setLooping 是推荐方法
        music_.play();
    } else {
        currentFile_.clear();
    }
}

void MusicPlayer::pause() {
    if (music_.getStatus() == sf::SoundSource::Status::Playing)
        music_.pause();
}

void MusicPlayer::resume() {
    // ★ 总开关关闭时，任何"恢复"调用（如暂停浮层退出）都不出声
    if (!m_enabled) return;
    if (music_.getStatus() == sf::SoundSource::Status::Paused)
        music_.play();
}

void MusicPlayer::stop() {
    music_.stop();
    currentFile_.clear();
}

void MusicPlayer::setVolume(float volume) {
    music_.setVolume(volume);
}

void MusicPlayer::setLoop(bool loop) {
    music_.setLooping(loop);   // 转发到 setLooping
}

bool MusicPlayer::isPlaying() const {
    return music_.getStatus() == sf::SoundSource::Status::Playing;
}

bool MusicPlayer::isPaused() const {
    return music_.getStatus() == sf::SoundSource::Status::Paused;
}

bool MusicPlayer::isStopped() const {
    return music_.getStatus() == sf::SoundSource::Status::Stopped;
}

std::string MusicPlayer::getCurrentMusicName() const {
    return currentFile_;
}

// ★ 音乐总开关实现：
//   关闭 → 用 stop() 而不是 pause()：SFML 3 文档（SoundStream.hpp）说明 stop() 会
//          "reset the playing position (unlike pause())" 并结束流的推进 ⇒ 释放流/缓冲，
//          更省资源；currentFile_ 保留为"请求过的文件"，供重新打开时用。
//   打开 → 重新 play()（openFromFile 会把位置归零）⇒ 必然从头播。
void MusicPlayer::setEnabled(bool on) {
    if (m_enabled == on) return;
    m_enabled = on;

    if (!m_enabled) {
        music_.stop();     // 不是 pause()：见上方说明
        return;
    }

    if (currentFile_.empty()) return;
    play(currentFile_, m_loop);
}

// ==================== 用户音量应用 ====================

namespace {
constexpr float kMusicBaseVolume = 10.f;    // 未调音量时的现状基准
constexpr float kSfxBaseVolume   = 100.f;
}

void applyAudioVolumes() {
    const GameSettings& gs = GameSettings::getInstance();
    MusicPlayer::getInstance().setVolume(kMusicBaseVolume * gs.musicVolume());
    SoundEffectPlayer::getInstance().setMasterVolume(kSfxBaseVolume * gs.sfxVolume());
}