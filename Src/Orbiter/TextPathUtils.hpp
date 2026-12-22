#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

namespace orbiter_utils {

// Single-pass O(N) HTML-to-Markdown-friendly text converter for Orbiter scenario descriptions.
// Handles null/empty, unclosed tags/entities, CRLF, and all Orbiter entities without O(N^2) churn.
inline std::string Html2TextSafe(const char *buf) {
    if (!buf || !*buf) return std::string();
    std::string_view in(buf);
    std::string out;
    out.reserve(in.size());

    size_t i = 0;
    const size_t n = in.size();
    while (i < n) {
        char c = in[i];
        if (c == '<') {
            size_t close = in.find('>', i + 1);
            if (close == std::string_view::npos) {
                // Unclosed '<': preserve literal character instead of dropping rest of text
                out.push_back(c);
                ++i;
                continue;
            }
            std::string tag;
            tag.reserve(close - i - 1);
            for (size_t k = i + 1; k < close; ++k) {
                tag.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(in[k]))));
            }
            if (tag == "h1") {
                out.append("# ");
            } else if (tag == "/h1" || tag == "/p" || tag == "br" || tag == "br/") {
                out.push_back('\n');
            } else if (tag == "p") {
                out.append("\n\n");
            }
            i = close + 1;
        } else if (c == '&') {
            size_t semi = in.find(';', i + 1);
            if (semi != std::string_view::npos && semi - i <= 10) {
                std::string_view ent = in.substr(i + 1, semi - i - 1);
                if (ent == "lt") { out.push_back('<'); i = semi + 1; continue; }
                if (ent == "gt") { out.push_back('>'); i = semi + 1; continue; }
                if (ent == "amp") { out.push_back('&'); i = semi + 1; continue; }
                if (ent == "quot") { out.push_back('"'); i = semi + 1; continue; }
                if (ent == "nbsp") { out.push_back(' '); i = semi + 1; continue; }
                if (ent == "le") { out.append("<="); i = semi + 1; continue; }
                if (ent == "ge") { out.append(">="); i = semi + 1; continue; }
            }
            out.push_back('&');
            ++i;
        } else if (c == '\r') {
            ++i;
        } else {
            out.push_back(c);
            ++i;
        }
    }
    return out;
}

// O(N) in-memory block scanner for BEGIN_<blockname> ... END_<blockname>
inline std::string ScanFileDescFromString(std::string_view content, std::string_view blockname) {
    if (content.empty() || blockname.empty() || blockname.size() > 200) return std::string();
    std::string beginMarker = "BEGIN_";
    beginMarker.append(blockname);
    std::string endMarker = "END_";
    endMarker.append(blockname);

    std::string result;
    bool inBlock = false;
    size_t pos = 0;
    const size_t n = content.size();
    while (pos < n) {
        size_t eol = content.find('\n', pos);
        if (eol == std::string_view::npos) eol = n;
        std::string_view line = content.substr(pos, eol - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);

        if (!inBlock) {
            if (line == beginMarker) {
                inBlock = true;
            }
        } else {
            if (line == endMarker) {
                break;
            }
            result.append(line);
            result.push_back('\n');
        }
        if (eol == n) break;
        pos = eol + 1;
    }
    return result;
}

// Pure parser for LoadFixedModules startup directory entries (Android/Linux lib*.so)
inline std::optional<std::string> ParseStartupModuleName(std::string_view d_name, bool is_regular_file) {
    if (!is_regular_file || d_name.empty()) return std::nullopt;
    if (d_name == "." || d_name == ".." || d_name[0] == '.') return std::nullopt;
    if (d_name.find('/') != std::string_view::npos || d_name.find('\\') != std::string_view::npos) {
        return std::nullopt;
    }
    if (d_name.size() <= 6) return std::nullopt; // Need at least "libX.so"
    if (d_name.substr(0, 3) != "lib") return std::nullopt;

    std::string_view ext = d_name.substr(d_name.size() - 3);
    if (!((ext[0] == '.') && (ext[1] == 's' || ext[1] == 'S') && (ext[2] == 'o' || ext[2] == 'O'))) {
        return std::nullopt;
    }
    std::string stem(d_name.substr(3, d_name.size() - 6));
    if (stem.empty() || stem == "." || stem == "..") return std::nullopt;
    return stem;
}

// Pure basename extractor for oapiModuleLoad
inline std::optional<std::string> ExtractModuleBasename(const char *name) {
    if (!name || !*name) return std::nullopt;
    std::string_view s(name);
    size_t slash = s.find_last_of("/\\");
    std::string_view base = (slash != std::string_view::npos) ? s.substr(slash + 1) : s;
    if (base.empty() || base == "." || base == "..") return std::nullopt;
    return std::string(base);
}

// Safe normal-map filename builder (replaces unsafe strcpy(&buf[strlen-4], "_norm.dds"))
inline std::optional<std::string> BuildNormTextureName(const char *fname) {
    if (!fname) return std::nullopt;
    std::string s(fname);
    if (s.size() < 4) return std::nullopt;
    s.replace(s.size() - 4, 4, "_norm.dds");
    return s;
}

} // namespace orbiter_utils
