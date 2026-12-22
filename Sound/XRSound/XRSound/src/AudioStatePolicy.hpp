#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace orbiter_audio {

constexpr size_t kMaxFireAndForget = 32;

inline bool ClampVolume(float vol, float &out) {
    if (!std::isfinite(vol)) return false;
    out = std::max(0.0f, vol);
    return true;
}

inline bool ClampPan(float pan, float &out) {
    if (!std::isfinite(pan)) return false;
    out = std::clamp(pan, -1.0f, 1.0f);
    return true;
}

inline bool ValidatePlaybackSpeed(float speed) {
    return std::isfinite(speed) && speed > 0.0f;
}

inline bool MsToPcmFrame(uint32_t posMs, uint32_t sampleRate, uint64_t &outFrame) {
    if (sampleRate == 0u) return false;
    outFrame = (static_cast<uint64_t>(posMs) * static_cast<uint64_t>(sampleRate)) / 1000ull;
    return true;
}

inline uint32_t PcmFrameToMs(uint64_t cursorFrames, uint32_t sampleRate) {
    if (sampleRate == 0u) return 0u;
    uint64_t ms = (cursorFrames * 1000ull + (sampleRate / 2u)) / static_cast<uint64_t>(sampleRate);
    if (ms > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
        return std::numeric_limits<uint32_t>::max();
    }
    return static_cast<uint32_t>(ms);
}

} // namespace orbiter_audio
