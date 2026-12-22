#ifdef __ANDROID__
#define MINIAUDIO_IMPLEMENTATION
#endif

#include "ISound.h"
#include "AudioStatePolicy.hpp"
#include <stdlib.h>
#include <vector>
#include <cstring>
#include <algorithm>
#include <cctype>
#include <cmath>

#ifdef __ANDROID__
#include <unistd.h>
#include <sys/stat.h>
#include <android/log.h>

#define XRSOUND_LOG_TAG "OrbiterXRSound"

namespace {
std::mutex g_enginesMutex;
std::vector<std::weak_ptr<AndroidAudioEngineState>> g_activeEngines;

// Transparently resolve .wav/.ogg paths to compressed .mp3 equivalents when packaged for mobile.
std::string ResolveAudioPath(const char *soundFileName) {
    if (!soundFileName || soundFileName[0] == '\0') return {};
    if (access(soundFileName, R_OK) == 0) return std::string(soundFileName);
    std::string path(soundFileName);
    auto dot = path.rfind('.');
    if (dot != std::string::npos) {
        std::string ext = path.substr(dot);
        std::transform(ext.begin(), ext.end(), ext.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".wav" || ext == ".ogg") {
            std::string mp3Path = path.substr(0, dot) + ".mp3";
            if (access(mp3Path.c_str(), R_OK) == 0) {
                return mp3Path;
            }
        }
    }
    return path;
}
} // namespace

extern "C" void orbiter_xrsound_set_background_paused(bool paused) {
    // Snapshot live states under g_enginesMutex, then release before locking each engine
    // to prevent lock-order inversion and UI-thread stalls.
    std::vector<std::shared_ptr<AndroidAudioEngineState>> live;
    {
        std::lock_guard<std::mutex> lock(g_enginesMutex);
        auto it = g_activeEngines.begin();
        while (it != g_activeEngines.end()) {
            auto state = it->lock();
            if (!state) {
                it = g_activeEngines.erase(it);
                continue;
            }
            live.push_back(std::move(state));
            ++it;
        }
    }
    for (auto &state : live) {
        std::lock_guard<std::mutex> elock(state->mutex);
        if (state->initialized && state->bgPaused != paused) {
            if (paused) {
                ma_engine_stop(&state->engine);
            } else {
                ma_engine_start(&state->engine);
            }
            state->bgPaused = paused;
        }
    }
}

ISoundEngine::ISoundEngine() : m_state(std::make_shared<AndroidAudioEngineState>()) {
    ma_engine_config cfg = ma_engine_config_init();
    ma_result res = ma_engine_init(&cfg, &m_state->engine);
    if (res == MA_SUCCESS) {
        m_state->initialized = true;
        {
            std::lock_guard<std::mutex> lock(g_enginesMutex);
            g_activeEngines.push_back(m_state);
        }
        __android_log_print(ANDROID_LOG_INFO, XRSOUND_LOG_TAG,
            "miniaudio engine initialised (sampleRate=%u)", ma_engine_get_sample_rate(&m_state->engine));
    } else {
        __android_log_print(ANDROID_LOG_ERROR, XRSOUND_LOG_TAG,
            "ma_engine_init failed (err=%d)", (int)res);
    }
}

ISoundEngine::~ISoundEngine() {
    if (!m_state) return;
    // CRITICAL (P0 Self-Deadlock Fix): NEVER call `delete s` while holding m_state->mutex,
    // because ~ISound() acquires m_state->mutex! Collect into toDelete and delete outside lock.
    std::vector<ISound *> toDelete;
    {
        std::lock_guard<std::mutex> lock(m_state->mutex);
        toDelete.reserve(m_state->fireAndForget.size());
        for (ISound *s : m_state->fireAndForget) {
            m_state->activeSounds.erase(s);
            s->invalidateFromEngineLocked();
            toDelete.push_back(s);
        }
        m_state->fireAndForget.clear();

        // Safely invalidate any still-tracked sounds owned by callers BEFORE ma_engine_uninit
        for (ISound *s : m_state->activeSounds) {
            s->invalidateFromEngineLocked();
        }
        m_state->activeSounds.clear();

        if (m_state->initialized) {
            ma_engine_uninit(&m_state->engine);
            m_state->initialized = false;
        }
    }
    for (ISound *s : toDelete) {
        delete s;
    }
}

void ISoundEngine::drop() {
    // Lifecycle managed by XRSoundEngine owner
}

void ISoundEngine::collectFinishedLocked(std::vector<ISound *> &toDelete) {
    auto it = m_state->fireAndForget.begin();
    while (it != m_state->fireAndForget.end()) {
        if ((*it)->isFinishedLocked()) {
            ISound *s = *it;
            m_state->activeSounds.erase(s);
            s->invalidateFromEngineLocked();
            toDelete.push_back(s);
            it = m_state->fireAndForget.erase(it);
        } else {
            ++it;
        }
    }
    // O(1) FIFO cap enforcement on deque (32 voice cap)
    while (m_state->fireAndForget.size() > orbiter_audio::kMaxFireAndForget) {
        ISound *oldest = m_state->fireAndForget.front();
        m_state->fireAndForget.pop_front();
        m_state->activeSounds.erase(oldest);
        oldest->invalidateFromEngineLocked();
        toDelete.push_back(oldest);
    }
}

ISound *ISoundEngine::play2D(const char *soundFileName, bool playLooped, bool startPaused, bool track) {
    if (!m_state || !soundFileName || soundFileName[0] == '\0') {
        return nullptr;
    }

    std::vector<ISound *> toDelete;
    {
        std::lock_guard<std::mutex> lock(m_state->mutex);
        if (!m_state->initialized) return nullptr;
        collectFinishedLocked(toDelete);
    }
    for (ISound *s : toDelete) {
        delete s;
    }

    ISound *snd = new ISound(m_state, soundFileName, playLooped, startPaused);
    if (!snd->isValid()) {
        delete snd;
        return nullptr;
    }

    if (startPaused || track) {
        return snd;
    }

    bool shouldDeleteNow = false;
    {
        std::lock_guard<std::mutex> lock(m_state->mutex);
        if (!m_state->initialized || !snd->isValid()) {
            m_state->activeSounds.erase(snd);
            snd->invalidateFromEngineLocked();
            shouldDeleteNow = true;
        } else {
            m_state->fireAndForget.push_back(snd);
        }
    }
    if (shouldDeleteNow) {
        delete snd;
    }
    return nullptr;
}

const char *ISoundEngine::getDriverName() {
    return "miniaudio (AAudio/OpenSLES)";
}

unsigned int ISoundEngine::preload(const char *soundFileName) {
    if (!soundFileName || soundFileName[0] == '\0') {
        return 0;
    }
    std::string resolved = ResolveAudioPath(soundFileName);
    return (!resolved.empty() && access(resolved.c_str(), R_OK) == 0) ? 1u : 0u;
}

ISound::ISound(std::shared_ptr<AndroidAudioEngineState> state, const char *soundFileName, bool looped, bool paused)
    : m_state(std::move(state)), m_valid(false), m_pan(0.0f), m_speed(1.0f), m_sampleRate(0) {
    std::memset(&m_sound, 0, sizeof(m_sound));
    if (!m_state || !soundFileName) {
        return;
    }

    std::string resolvedPath = ResolveAudioPath(soundFileName);
    const char *actualPath = resolvedPath.c_str();

    // Stream large files (>256KB, e.g., music/ambience) to prevent main-thread decode stutter & RAM bloat;
    // decode short SFX asynchronously without 3D spatialization overhead.
    ma_uint32 flags = MA_SOUND_FLAG_NO_SPATIALIZATION;
    struct stat st;
    if (stat(actualPath, &st) == 0 && st.st_size > 262144) {
        flags |= MA_SOUND_FLAG_STREAM;
    } else {
        flags |= MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_ASYNC;
    }

    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (!m_state->initialized) return;

    ma_result res = ma_sound_init_from_file(&m_state->engine, actualPath, flags, NULL, NULL, &m_sound);
    if (res != MA_SUCCESS) {
        __android_log_print(ANDROID_LOG_WARN, XRSOUND_LOG_TAG,
            "Failed to load sound %s (err=%d)", actualPath, (int)res);
        return;
    }

    // Cache sample rate once at init (zero repeated format queries per get/setPlayPosition)
    ma_uint32 sr = 0;
    if (ma_sound_get_data_format(&m_sound, nullptr, nullptr, &sr, nullptr, 0) != MA_SUCCESS || sr == 0) {
        sr = ma_engine_get_sample_rate(&m_state->engine);
    }
    m_sampleRate = sr;

    m_valid.store(true, std::memory_order_release);
    m_state->activeSounds.insert(this);
    ma_sound_set_looping(&m_sound, looped ? MA_TRUE : MA_FALSE);
    if (!paused) {
        ma_result sres = ma_sound_start(&m_sound);
        if (sres != MA_SUCCESS) {
            __android_log_print(ANDROID_LOG_WARN, XRSOUND_LOG_TAG,
                "ma_sound_start failed for %s (err=%d)", soundFileName, (int)sres);
        }
    }
}

void ISound::invalidateFromEngineLocked() {
    if (m_valid.exchange(false, std::memory_order_acq_rel)) {
        ma_sound_uninit(&m_sound);
    }
}

ISound::~ISound() {
    if (m_state) {
        std::lock_guard<std::mutex> lock(m_state->mutex);
        m_state->activeSounds.erase(this);
        if (m_valid.exchange(false, std::memory_order_acq_rel)) {
            ma_sound_uninit(&m_sound);
        }
    }
}

bool ISound::isFinishedLocked() {
    if (!m_valid.load(std::memory_order_acquire)) return true;
    return ma_sound_at_end(&m_sound) != MA_FALSE;
}

bool ISound::isFinished() {
    if (!m_state || !m_valid.load(std::memory_order_acquire)) return true;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    return isFinishedLocked();
}

void ISound::setVolume(float vol) {
    float clamped = 0.0f;
    if (!m_state || !orbiter_audio::ClampVolume(vol, clamped)) return;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (m_valid.load(std::memory_order_acquire)) {
        ma_sound_set_volume(&m_sound, clamped);
    }
}

void ISound::setIsLooped(bool looped) {
    if (!m_state) return;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (m_valid.load(std::memory_order_acquire)) {
        ma_sound_set_looping(&m_sound, looped ? MA_TRUE : MA_FALSE);
    }
}

void ISound::setIsPaused(bool paused) {
    if (!m_state) return;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (!m_valid.load(std::memory_order_acquire)) return;
    if (paused) {
        ma_sound_stop(&m_sound);
    } else {
        ma_sound_start(&m_sound);
    }
}

void ISound::setPan(float pan) {
    float clamped = 0.0f;
    if (!orbiter_audio::ClampPan(pan, clamped)) return;
    m_pan.store(clamped, std::memory_order_release);
    if (!m_state) return;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (m_valid.load(std::memory_order_acquire)) {
        ma_sound_set_pan(&m_sound, clamped);
    }
}

float ISound::getPan() {
    return m_pan.load(std::memory_order_acquire);
}

bool ISound::setPlaybackSpeed(float speed) {
    if (!orbiter_audio::ValidatePlaybackSpeed(speed)) return false;
    m_speed.store(speed, std::memory_order_release);
    if (!m_state) return true;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (m_valid.load(std::memory_order_acquire)) {
        ma_sound_set_pitch(&m_sound, speed);
    }
    return true;
}

float ISound::getPlaybackSpeed() {
    return m_speed.load(std::memory_order_acquire);
}

bool ISound::setPlayPosition(unsigned int pos) {
    if (!m_state) return false;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (!m_valid.load(std::memory_order_acquire)) return false;
    uint64_t frame = 0;
    if (!orbiter_audio::MsToPcmFrame(pos, m_sampleRate, frame)) return false;
    return ma_sound_seek_to_pcm_frame(&m_sound, frame) == MA_SUCCESS;
}

unsigned int ISound::getPlayPosition() {
    if (!m_state) return 0;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (!m_valid.load(std::memory_order_acquire)) return 0;
    ma_uint64 cursor = 0;
    if (ma_sound_get_cursor_in_pcm_frames(&m_sound, &cursor) != MA_SUCCESS) {
        return 0;
    }
    return orbiter_audio::PcmFrameToMs(cursor, m_sampleRate);
}

void ISound::drop() {
    stop();
    delete this;
}

void ISound::stop() {
    if (!m_state) return;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    if (m_valid.load(std::memory_order_acquire)) {
        ma_sound_stop(&m_sound);
    }
}

#else

#include <sndfile.h>

static void CheckError(const char *msg) {
    ALCenum error;

    error = alGetError();
    if (error != AL_NO_ERROR) {
        fprintf(stderr, "alGetError == %d\n", error);
        exit(1);
    }
}

static std::vector<std::string> GetAudioDevices()
{
    const ALCchar *devices = alcGetString(NULL, ALC_DEVICE_SPECIFIER);
    std::vector<std::string> ret;

    const ALCchar *next = devices + 1;
    size_t len = 0;

    while (devices && *devices != '\0' && next && *next != '\0') {
            ret.push_back(devices);
            len = strlen(devices);
            devices += (len + 1);
            next += (len + 2);
    }
    return ret;
}

ISoundEngine::ISoundEngine() {
    m_Initialised = false;

    auto v = GetAudioDevices();

    m_device = alcOpenDevice(v[0].c_str());
    if(m_device) {
        m_context = alcCreateContext(m_device, NULL);
        if(m_context) {
            if (alcMakeContextCurrent(m_context)) {
                m_Initialised = true;
            } else {
                alcDestroyContext(m_context);
                alcCloseDevice(m_device);
            }
        } else {
            alcCloseDevice(m_device);
        }
    }
    CheckError("ISoundEngine::ISoundEngine");
}
 
ISoundEngine::~ISoundEngine() {
    if(m_Initialised) {
        alcMakeContextCurrent(NULL);
        alcDestroyContext(m_context);
        alcCloseDevice(m_device);
    }
}

void ISoundEngine::drop() {
    printf("ISoundEngine::drop\n");
}
//Only returns a pointer to an ISound if the parameters 'track', 'startPaused' or 'enableSoundEffects' have been set to true.
ISound *ISoundEngine::play2D(const char *soundFileName, bool playLooped, bool startPaused, bool track) {
    //printf("ISoundEngine::play2D %s %x\n", soundFileName, this);

    auto v = m_buffers.find(soundFileName);
    ALuint buffer = 0;
    if(v==m_buffers.end()) {
        //printf("ISoundEngine::play2D: late loading of %s\n", soundFileName);
        buffer = preload(soundFileName);
    } else {
        //printf("ISoundEngine::play2D: using cache\n");
        buffer = v->second;
    }

    if(buffer == 0) {
        fprintf(stderr,"failed to create buffer for %s\n", soundFileName);
        exit(EXIT_FAILURE);
    }

    ISound *snd = new ISound(buffer, playLooped, startPaused);

    if(startPaused || track)
        return snd;
    else
        return nullptr;
}

const char *ISoundEngine::getDriverName() { 
    printf("ISoundEngine::getDriverName\n");
    return "OpenAL";
}

static ALuint LoadSound(const char *Filename)
{
    printf("Loading %s\n", Filename);
    // Ouverture du fichier audio avec libsndfile
    SF_INFO FileInfos;
    SNDFILE* File = sf_open(Filename, SFM_READ, &FileInfos);
    if (!File) {
        fprintf(stderr, "Failed to open %s\n", Filename);
        abort();
        return 0;
    }

    // Lecture du nombre d'échantillons et du taux d'échantillonnage (nombre d'échantillons à lire par seconde)
    ALsizei NbSamples  = static_cast<ALsizei>(FileInfos.channels * FileInfos.frames);
    ALsizei SampleRate = static_cast<ALsizei>(FileInfos.samplerate);

    // Lecture des échantillons audio au format entier 16 bits signé (le plus commun)
    std::vector<ALshort> Samples(NbSamples);
    if (sf_read_short(File, &Samples[0], NbSamples) < NbSamples) {
        fprintf(stderr, "Failed to read %s\n", Filename);
        abort();
        return 0;
    }

    // Fermeture du fichier
    sf_close(File);

    // Détermination du format en fonction du nombre de canaux
    ALenum Format;
    switch (FileInfos.channels)
    {
        case 1 :  Format = AL_FORMAT_MONO16;   break;
        case 2 :  Format = AL_FORMAT_STEREO16; break;
        default : return 0;
    }

    // Création du tampon OpenAL
    ALuint Buffer;
    alGenBuffers(1, &Buffer);

    // Remplissage avec les échantillons lus
    alBufferData(Buffer, Format, &Samples[0], NbSamples * sizeof(ALushort), SampleRate);
 
    // Vérification des erreurs
    if (alGetError() != AL_NO_ERROR) {
        fprintf(stderr, "alBufferData Error on %s\n", Filename);
        abort();
        return 0;
    }
 
    return Buffer;
}

ALuint ISoundEngine::preload(const char *soundFileName) {
    auto v = m_buffers.find(soundFileName);
    if(v == m_buffers.end()) {
        ALuint buffer = LoadSound(soundFileName);
        if(buffer == 0) {
            fprintf(stderr,"failed to create buffer for %s\n", soundFileName);
            exit(EXIT_FAILURE);
        }
        m_buffers.insert({soundFileName, buffer});
        return buffer;
    }
    return v->second;
}

ISound::ISound(ALuint buffer, bool looped, bool paused) {
    alGenSources((ALuint)1, &m_source);
    CheckError("alGenSources");

    alSourcef(m_source, AL_PITCH, 1);
    CheckError("alSourcef(m_source, AL_PITCH, 1)");

    alSourcef(m_source, AL_GAIN, 1);
    CheckError("alSourcef(m_source, AL_GAIN, 1)");

    alSource3f(m_source, AL_POSITION, 0, 0, 0);
    CheckError("alSource3f(m_source, AL_POSITION, 0, 0, 0)");

    alSource3f(m_source, AL_VELOCITY, 0, 0, 0);
    CheckError("alSource3f(m_source, AL_VELOCITY, 0, 0, 0)");

    alSourcei(m_source, AL_LOOPING, looped ? AL_TRUE : AL_FALSE);
    CheckError("alSourcei(m_source, AL_LOOPING, looped ? AL_TRUE : AL_FALSE)");

    alSourcei(m_source, AL_BUFFER, buffer);
    CheckError("alSourcei(m_source, AL_BUFFER, buffer)");
}
ISound::~ISound() {
    alDeleteSources(1, &m_source);
    CheckError("alDeleteSources(1, &m_source)");
}

bool ISound::isFinished() {
    ALint source_state;
    alGetSourcei(m_source, AL_SOURCE_STATE, &source_state);
    CheckError("alGetSourcei(m_source, AL_SOURCE_STATE, &source_state)");
    // check for errors
    return source_state == AL_STOPPED;
}
void ISound::setVolume(float vol) {
    //printf("ISound::setvolume %f\n", vol);
    alSourcef(m_source, AL_GAIN,vol);
    CheckError("alSourcef(m_source, AL_GAIN,vol)");
}
void ISound::setIsLooped(bool looped) {
    //printf("ISound::setIsLooped %d\n",looped);
    alSourcei(m_source, AL_LOOPING, looped ? AL_TRUE : AL_FALSE);
    CheckError("alSourcei(m_source, AL_LOOPING, looped ? AL_TRUE : AL_FALSE)");
}
void ISound::setIsPaused(bool paused) {
    //printf("ISound::setIsPaused %d\n",paused);
    if(paused) {
        alSourcePause(m_source);
    } else {
        ALint source_state;
        alGetSourcei(m_source, AL_SOURCE_STATE, &source_state);
        if(source_state != AL_PLAYING)
            alSourcePlay(m_source);
    }
    CheckError("alSourcePlay/alSourcePause");
}
void ISound::setPan(float pan) {
    printf("ISound::setpan %f\n", pan);
}
float ISound::getPan() {
    printf("ISound::getPan\n");
    return 0.0f;
}
bool ISound::setPlaybackSpeed(float speed) {
    printf("ISound::setPlaybackSpeed %f\n", speed); return true;
}
float ISound::getPlaybackSpeed() {
    printf("ISound::getPlaybackSpeed\n");
    return 1.0f;
}
bool ISound::setPlayPosition(unsigned int pos) {
    printf("ISound::setPlayPosition %d\n", pos);
    return true;
}
unsigned int ISound::getPlayPosition() {
    printf("ISound::getPlayPosition\n");
    return 0;
}
void ISound::drop() {
    //printf("ISound::drop\n");
    alSourceStop(m_source);
    delete this;
}
void ISound::stop() {
//    printf("ISound::stop\n");
    alSourceStop(m_source);
    CheckError("alSourceStop(m_source)/alSourcePause");
}

#endif
