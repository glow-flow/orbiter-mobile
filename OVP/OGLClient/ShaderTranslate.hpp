#pragma once

#include <algorithm>
#include <cmath>
#include <string>

namespace orbiter_shader {

// Translates desktop GLSL 330 (#version 330 [core]) to GLES 3.00 es.
// Strict line-start directive matching (ignores comments), handles CRLF, and is idempotent.
inline std::string TranslateGLSLToGLES300(const std::string &src, bool isFragment = false) {
    if (src.empty()) return src;

    // Idempotence: already translated to GLES 300 es
    size_t pos = 0;
    while (pos < src.size()) {
        size_t lineEnd = src.find('\n', pos);
        if (lineEnd == std::string::npos) lineEnd = src.size();

        size_t first = pos;
        while (first < lineEnd && (src[first] == ' ' || src[first] == '\t' || src[first] == '\r')) {
            ++first;
        }
        // Skip empty lines and single-line comments
        if (first < lineEnd && src[first] == '#') {
            std::string line = src.substr(first, lineEnd - first);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("#version 300 es", 0) == 0) {
                return src;
            }
            if (line.rfind("#version 330", 0) == 0) {
                const std::string header = isFragment
                    ? "#version 300 es\nprecision highp float;\nprecision highp int;"
                    : "#version 300 es\nprecision highp float;\nprecision highp int;";
                std::string out;
                out.reserve(src.size() + header.size());
                out.append(src, 0, first);
                out.append(header);
                if (lineEnd < src.size()) {
                    out.append(src, lineEnd, src.size() - lineEnd);
                }
                return out;
            }
        }
        if (lineEnd == src.size()) break;
        pos = lineEnd + 1;
    }
    return src;
}

// Host C++ mirror of Common.inc lumaBasedReinhardToneMapping (NaN/Inf/negative safe)
struct Vec3f { float x, y, z; };

inline Vec3f LumaReinhardToneMapSafe(Vec3f color) {
    auto safeChan = [](float c) -> float {
        if (!std::isfinite(c) || c < 0.0f) return 0.0f;
        return std::min(c, 1e4f);
    };
    color.x = safeChan(color.x);
    color.y = safeChan(color.y);
    color.z = safeChan(color.z);
    float luma = color.x * 0.2126f + color.y * 0.7152f + color.z * 0.0722f;
    if (luma > 1e-5f) {
        float capped = std::min(luma, 1e4f);
        float scale = 1.3f / (1.0f + capped);
        color.x *= scale;
        color.y *= scale;
        color.z *= scale;
    }
    return color;
}

} // namespace orbiter_shader
