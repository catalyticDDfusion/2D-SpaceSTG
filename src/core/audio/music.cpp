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

    activeSounds_.remove_if(
        [](const sf::Sound& s) { return s.getStatus() == sf::SoundSource::Status::Stopped; });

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


MusicPlayer& MusicPlayer::getInstance() {
    static MusicPlayer instance;
    return instance;
}

void MusicPlayer::play(const std::string& filename, bool loop) {
    m_loop = loop;

    if (!m_enabled) {
        currentFile_ = filename;
        if (music_.getStatus() != sf::SoundSource::Status::Stopped)
            music_.stop();
        return;
    }

    if (currentFile_ == filename && !isStopped() && !isPaused())
        return;

    if (music_.getStatus() != sf::SoundSource::Status::Stopped)
        music_.stop();

    if (music_.openFromFile(filename)) {
        currentFile_ = filename;
        music_.setLooping(loop);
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
    music_.setLooping(loop);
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

void MusicPlayer::setEnabled(bool on) {
    if (m_enabled == on) return;
    m_enabled = on;

    if (!m_enabled) {
        music_.stop();
        return;
    }

    if (currentFile_.empty()) return;
    play(currentFile_, m_loop);
}


namespace {
constexpr float kMusicBaseVolume = 10.f;
constexpr float kSfxBaseVolume   = 100.f;
}

void applyAudioVolumes() {
    const GameSettings& gs = GameSettings::getInstance();
    MusicPlayer::getInstance().setVolume(kMusicBaseVolume * gs.musicVolume());
    SoundEffectPlayer::getInstance().setMasterVolume(kSfxBaseVolume * gs.sfxVolume());
}
