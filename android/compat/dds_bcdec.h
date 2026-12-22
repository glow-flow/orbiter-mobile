#pragma once
// MIT-licensed CPU BC1/BC2/BC3 (DXT1/DXT3/DXT5) + uncompressed DDS loader for OpenGL ES 3.2
// Enables Orbiter DDS/.tex assets to load cleanly on Arm Mali-G76 GPUs that lack S3TC hardware.

#include <GLES3/gl32.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace orbiter_android {

inline uint32_t read_u32_le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline uint16_t read_u16_le(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

inline void unpack_rgb565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
    r = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
    g = (uint8_t)(((c >> 5) & 0x3F) * 255 / 63);
    b = (uint8_t)((c & 0x1F) * 255 / 31);
}

inline void decode_bc1_block(const uint8_t* src, uint8_t* dst, int dst_stride, bool opaque_alpha) {
    uint16_t c0 = read_u16_le(src);
    uint16_t c1 = read_u16_le(src + 2);
    uint8_t col[4][4];
    unpack_rgb565(c0, col[0][0], col[0][1], col[0][2]); col[0][3] = 255;
    unpack_rgb565(c1, col[1][0], col[1][1], col[1][2]); col[1][3] = 255;

    if (c0 > c1 || opaque_alpha) {
        for (int k = 0; k < 3; ++k) {
            col[2][k] = (uint8_t)((2 * col[0][k] + col[1][k] + 1) / 3);
            col[3][k] = (uint8_t)((col[0][k] + 2 * col[1][k] + 1) / 3);
        }
        col[2][3] = 255;
        col[3][3] = 255;
    } else {
        for (int k = 0; k < 3; ++k) {
            col[2][k] = (uint8_t)((col[0][k] + col[1][k]) / 2);
            col[3][k] = 0;
        }
        col[2][3] = 255;
        col[3][3] = 0;
    }

    uint32_t bits = read_u32_le(src + 4);
    for (int y = 0; y < 4; ++y) {
        uint8_t* row = dst + y * dst_stride;
        for (int x = 0; x < 4; ++x) {
            uint32_t idx = (bits >> (2 * (y * 4 + x))) & 3u;
            row[x * 4 + 0] = col[idx][0];
            row[x * 4 + 1] = col[idx][1];
            row[x * 4 + 2] = col[idx][2];
            row[x * 4 + 3] = col[idx][3];
        }
    }
}

inline void decode_bc2_block(const uint8_t* src, uint8_t* dst, int dst_stride) {
    decode_bc1_block(src + 8, dst, dst_stride, true);
    for (int y = 0; y < 4; ++y) {
        uint16_t arow = read_u16_le(src + y * 2);
        uint8_t* row = dst + y * dst_stride;
        for (int x = 0; x < 4; ++x) {
            uint8_t a4 = (uint8_t)((arow >> (x * 4)) & 0xF);
            row[x * 4 + 3] = (uint8_t)(a4 | (a4 << 4));
        }
    }
}

inline void decode_bc3_block(const uint8_t* src, uint8_t* dst, int dst_stride) {
    decode_bc1_block(src + 8, dst, dst_stride, true);
    uint8_t a[8];
    a[0] = src[0];
    a[1] = src[1];
    if (a[0] > a[1]) {
        for (int i = 1; i <= 6; ++i)
            a[i + 1] = (uint8_t)(((7 - i) * a[0] + i * a[1] + 3) / 7);
    } else {
        for (int i = 1; i <= 4; ++i)
            a[i + 1] = (uint8_t)(((5 - i) * a[0] + i * a[1] + 2) / 5);
        a[6] = 0;
        a[7] = 255;
    }
    uint64_t abits = 0;
    for (int i = 0; i < 6; ++i)
        abits |= ((uint64_t)src[2 + i]) << (8 * i);

    for (int y = 0; y < 4; ++y) {
        uint8_t* row = dst + y * dst_stride;
        for (int x = 0; x < 4; ++x) {
            uint32_t idx = (uint32_t)((abits >> (3 * (y * 4 + x))) & 7u);
            row[x * 4 + 3] = a[idx];
        }
    }
}

inline void decode_bc_level(const uint8_t* src, uint8_t* rgba, int w, int h, int dxt_type) {
    int bx_count = (w + 3) / 4;
    int by_count = (h + 3) / 4;
    int block_bytes = (dxt_type == 1) ? 8 : 16;
    uint8_t block_rgba[4 * 4 * 4];

    for (int by = 0; by < by_count; ++by) {
        for (int bx = 0; bx < bx_count; ++bx) {
            const uint8_t* bsrc = src + (size_t)(by * bx_count + bx) * (size_t)block_bytes;
            if (dxt_type == 1) decode_bc1_block(bsrc, block_rgba, 16, false);
            else if (dxt_type == 3) decode_bc2_block(bsrc, block_rgba, 16);
            else decode_bc3_block(bsrc, block_rgba, 16);

            for (int py = 0; py < 4; ++py) {
                int y = by * 4 + py;
                if (y >= h) continue;
                for (int px = 0; px < 4; ++px) {
                    int x = bx * 4 + px;
                    if (x >= w) continue;
                    memcpy(rgba + ((size_t)y * (size_t)w + (size_t)x) * 4,
                           block_rgba + (py * 4 + px) * 4, 4);
                }
            }
        }
    }
}

inline bool has_s3tc_support() {
    static int cached = -1;
    if (cached >= 0) return cached == 1;
    GLint num_ext = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &num_ext);
    for (GLint i = 0; i < num_ext; ++i) {
        const char* ext = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, (GLuint)i));
        if (ext && strstr(ext, "texture_compression_s3tc") != nullptr) {
            cached = 1;
            return true;
        }
    }
    cached = 0;
    return false;
}

// Loads a single DDS image from memory (returns GL texture ID and optional consumed byte size).
// Decodes BC1/BC2/BC3 to RGBA8 on CPU whenever S3TC hardware extension is unavailable (e.g. Mali-G76).
inline GLuint load_dds_from_memory(const uint8_t* buf, size_t nbuf, bool repeat_wrap, size_t* out_consumed = nullptr) {
    if (!buf || nbuf < 128 || memcmp(buf, "DDS ", 4) != 0) return 0;

    uint32_t height = read_u32_le(buf + 12);
    uint32_t width  = read_u32_le(buf + 16);
    uint32_t mip_count = read_u32_le(buf + 28);
    uint32_t pf_flags  = read_u32_le(buf + 80);
    if (width == 0 || height == 0) return 0;
    if (mip_count == 0) mip_count = 1;

    const uint8_t* payload = buf + 128;
    size_t payload_avail = nbuf - 128;
    size_t offset = 0;

    GLuint tid = 0;
    glGenTextures(1, &tid);
    if (!tid) return 0;
    glBindTexture(GL_TEXTURE_2D, tid);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    mip_count > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);

    bool is_fourcc = (pf_flags & 0x4u) != 0;
    if (is_fourcc && buf[84] == 'D' && buf[85] == 'X' && buf[86] == 'T') {
        int dxt_type = 0;
        GLenum s3tc_fmt = 0;
        size_t block_size = 16;
        if (buf[87] == '1') { dxt_type = 1; s3tc_fmt = 0x83F1; block_size = 8; }
        else if (buf[87] == '3') { dxt_type = 3; s3tc_fmt = 0x83F2; block_size = 16; }
        else if (buf[87] == '5') { dxt_type = 5; s3tc_fmt = 0x83F3; block_size = 16; }
        else { glDeleteTextures(1, &tid); return 0; }

        bool use_hw = has_s3tc_support();
        std::vector<uint8_t> rgba;
        uint32_t w = width, h = height;
        uint32_t uploaded_mips = 0;
        for (uint32_t level = 0; level < mip_count; ++level) {
            size_t level_bytes = (size_t)((w + 3) / 4) * (size_t)((h + 3) / 4) * block_size;
            if (offset + level_bytes > payload_avail) break;
            if (use_hw) {
                glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)level, s3tc_fmt, (GLsizei)w, (GLsizei)h, 0,
                                       (GLsizei)level_bytes, payload + offset);
            } else {
                rgba.resize((size_t)w * (size_t)h * 4);
                decode_bc_level(payload + offset, rgba.data(), (int)w, (int)h, dxt_type);
                glTexImage2D(GL_TEXTURE_2D, (GLint)level, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0,
                             GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            }
            offset += level_bytes;
            uploaded_mips++;
            w = (w > 1) ? (w >> 1) : 1;
            h = (h > 1) ? (h >> 1) : 1;
        }
        if (uploaded_mips == 0) { glDeleteTextures(1, &tid); return 0; }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)(uploaded_mips - 1));
    } else {
        // Uncompressed 32-bit BGRA/RGBA or 24-bit BGR/RGB DDS
        uint32_t bpp = read_u32_le(buf + 88);
        uint32_t r_mask = read_u32_le(buf + 92);
        bool is_bgra = (r_mask == 0x00FF0000u);
        size_t px_bytes = (bpp == 24) ? 3 : 4;
        std::vector<uint8_t> rgba;
        uint32_t w = width, h = height;
        uint32_t uploaded_mips = 0;
        for (uint32_t level = 0; level < mip_count; ++level) {
            size_t level_bytes = (size_t)w * (size_t)h * px_bytes;
            if (offset + level_bytes > payload_avail) break;
            rgba.resize((size_t)w * (size_t)h * 4);
            const uint8_t* src = payload + offset;
            size_t count = (size_t)w * (size_t)h;
            for (size_t i = 0; i < count; ++i) {
                uint8_t c0 = src[i * px_bytes + 0];
                uint8_t c1 = src[i * px_bytes + 1];
                uint8_t c2 = src[i * px_bytes + 2];
                uint8_t c3 = (px_bytes == 4) ? src[i * px_bytes + 3] : 255;
                rgba[i * 4 + 0] = is_bgra ? c2 : c0;
                rgba[i * 4 + 1] = c1;
                rgba[i * 4 + 2] = is_bgra ? c0 : c2;
                rgba[i * 4 + 3] = c3;
            }
            glTexImage2D(GL_TEXTURE_2D, (GLint)level, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            offset += level_bytes;
            uploaded_mips++;
            w = (w > 1) ? (w >> 1) : 1;
            h = (h > 1) ? (h >> 1) : 1;
        }
        if (uploaded_mips == 0) { glDeleteTextures(1, &tid); return 0; }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)(uploaded_mips - 1));
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    if (out_consumed) *out_consumed = 128 + offset;
    return tid;
}

inline GLuint load_dds_file(const char* path, long ofs, bool repeat_wrap) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long total = ftell(f);
    if (total <= ofs || fseek(f, ofs, SEEK_SET) != 0) { fclose(f); return 0; }
    size_t n = (size_t)(total - ofs);
    std::vector<uint8_t> data(n);
    size_t got = fread(data.data(), 1, n, f);
    fclose(f);
    return load_dds_from_memory(data.data(), got, repeat_wrap);
}

inline int load_dds_blob(const char* path, GLuint* out_ids, int max_n, bool repeat_wrap) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long total = ftell(f);
    if (total <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    std::vector<uint8_t> data((size_t)total);
    size_t got = fread(data.data(), 1, (size_t)total, f);
    fclose(f);

    int loaded = 0;
    size_t pos = 0;
    while (loaded < max_n && pos + 128 <= got) {
        size_t consumed = 0;
        GLuint tid = load_dds_from_memory(data.data() + pos, got - pos, repeat_wrap, &consumed);
        if (!tid || consumed == 0) break;
        out_ids[loaded++] = tid;
        pos += consumed;
    }
    return loaded;
}

} // namespace orbiter_android
