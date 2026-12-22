#pragma once

#include <stdio.h>
#include <unordered_map>
#include <string>

#ifdef __ANDROID__
#include "miniaudio.h"
#include <vector>
#include <mutex>
#include <memory>
#include <unordered_set>

class ISound;

struct AndroidAudioEngineState {
    ma_engine engine;
    bool initialized = false;
    bool bgPaused = false;
    std::mutex mutex;
    std::unordered_set<ISound *> activeSounds;
    std::vector<ISound *> fireAndForget;
};

class ISound {
public:
    ISound(std::shared_ptr<AndroidAudioEngineState> state, const char *soundFileName, bool looped, bool paused);
    ~ISound();
    bool isValid() const { return m_valid; }
    void invalidateFromEngine();
    bool isFinished();
    void setVolume(float vol);
    void setIsLooped(bool looped);
    void setIsPaused(bool paused);
    void setPan(float pan);
    float getPan();
    bool setPlaybackSpeed(float speed);
    float getPlaybackSpeed();
    bool setPlayPosition(unsigned int pos);
    unsigned int getPlayPosition();
    void drop();
    void stop();
private:
    std::shared_ptr<AndroidAudioEngineState> m_state;
    ma_sound m_sound;
    bool m_valid;
    float m_pan;
    float m_speed;
};

class ISoundEngine {
public:
    ISoundEngine();
    ~ISoundEngine();
    void drop();
    ISound *play2D(const char *soundFileName, bool playLooped=false, bool startPaused=false, bool track=false);
    const char *getDriverName();
    unsigned int preload(const char *soundFileName);
private:
    void cleanupFinishedLocked();
    std::shared_ptr<AndroidAudioEngineState> m_state;
};

extern "C" void orbiter_xrsound_set_background_paused(bool paused);

#else

#include <AL/al.h>
#include <AL/alc.h>

class ISound {
public:
    ISound(ALuint buffer, bool looped, bool paused);
    ~ISound();
    bool isFinished();
    void setVolume(float vol);
    void setIsLooped(bool looped);
    void setIsPaused(bool paused);
    void setPan(float pan);
    float getPan();
    bool setPlaybackSpeed(float speed);
    float getPlaybackSpeed();
    bool setPlayPosition(unsigned int pos);
    unsigned int getPlayPosition();
    void drop();
    void stop();
private:
    ALuint m_source;
};

class ISoundEngine {
public:
    ISoundEngine();
    ~ISoundEngine();
    void drop();
    ISound *play2D(const char *soundFileName, bool playLooped=false, bool startPaused=false, bool track=false);
    const char *getDriverName();
    ALuint preload(const char *soundFileName);
private:
    bool m_Initialised;
    ALCdevice *m_device;
    ALCcontext *m_context;
    std::unordered_map<std::string, ALuint> m_buffers;
};

#endif
