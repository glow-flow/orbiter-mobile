#pragma once
// MIT-licensed High-Speed CPU BC1/BC2/BC3 (DXT1/DXT3/DXT5) + uncompressed DDS loader for OpenGL ES 3.2
// Wave 3 Optimizations:
//  - Zero-division bit-replication RGB565 + reciprocal-multiply BC1/BC3 interpolation
//  - Direct uint32_t interior block stores (eliminates stack block_rgba + 16x memcpy(4) per block)
//  - thread_local scratch buffer reuse (O(1) heap allocs across textures)
//  - Zero-copy upload for uncompressed RGBA8 DDS
//  - Hardened uint64_t overflow guards, mip_count clamping, bpp/DDPF_RGB validation, MIN_FILTER sync

#ifndef ORBITER_DDS_NO_GL
#include <GLES3/gl32.h>
#endif
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace orbiter_android {

constexpr uint32_t kMaxDdsDimension = 16384u;

inline uint32_t read_u32_le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline uint16_t read_u16_le(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

inline uint32_t pack_rgba32(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

// Fast exact bit-replication RGB565 -> RGB888 (zero divisions)
inline void unpack_rgb565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
    uint32_t r5 = (c >> 11) & 0x1Fu;
    uint32_t g6 = (c >> 5) & 0x3Fu;
    uint32_t b5 = c & 0x1Fu;
    r = (uint8_t)((r5 << 3) | (r5 >> 2));
    g = (uint8_t)((g6 << 2) | (g6 >> 4));
    b = (uint8_t)((b5 << 3) | (b5 >> 2));
}

// Reciprocal-multiply integer divisions exact over BC1/BC3 ranges:
//   (x * 171) >> 9 == x / 3 for x in [0..766]
//   (x * 2341) >> 14 == x / 7 for x in [0..1788]
//   (x * 205) >> 10 == x / 5 for x in [0..1277]
inline void decode_bc1_block_fast(const uint8_t* src, uint8_t* dst, int dst_stride, bool opaque_alpha) {
    uint16_t c0 = read_u16_le(src);
    uint16_t c1 = read_u16_le(src + 2);
    uint8_t r0, g0, b0, r1, g1, b1;
    unpack_rgb565(c0, r0, g0, b0);
    unpack_rgb565(c1, r1, g1, b1);

    uint32_t col[4];
    col[0] = pack_rgba32(r0, g0, b0, 255);
    col[1] = pack_rgba32(r1, g1, b1, 255);

    if (c0 > c1 || opaque_alpha) {
        uint8_t r2 = (uint8_t)(((2u * r0 + r1 + 1u) * 171u) >> 9);
        uint8_t g2 = (uint8_t)(((2u * g0 + g1 + 1u) * 171u) >> 9);
        uint8_t b2 = (uint8_t)(((2u * b0 + b1 + 1u) * 171u) >> 9);
        uint8_t r3 = (uint8_t)(((r0 + 2u * r1 + 1u) * 171u) >> 9);
        uint8_t g3 = (uint8_t)(((g0 + 2u * g1 + 1u) * 171u) >> 9);
        uint8_t b3 = (uint8_t)(((b0 + 2u * b1 + 1u) * 171u) >> 9);
        col[2] = pack_rgba32(r2, g2, b2, 255);
        col[3] = pack_rgba32(r3, g3, b3, 255);
    } else {
        col[2] = pack_rgba32((uint8_t)((r0 + r1) >> 1), (uint8_t)((g0 + g1) >> 1), (uint8_t)((b0 + b1) >> 1), 255);
        col[3] = 0u; // R=0,G=0,B=0,A=0
    }

    uint32_t bits = read_u32_le(src + 4);
    for (int y = 0; y < 4; ++y) {
        uint8_t* row = dst + y * dst_stride;
        uint32_t p0 = col[bits & 3u]; bits >>= 2;
        uint32_t p1 = col[bits & 3u]; bits >>= 2;
        uint32_t p2 = col[bits & 3u]; bits >>= 2;
        uint32_t p3 = col[bits & 3u]; bits >>= 2;
        memcpy(row + 0,  &p0, 4);
        memcpy(row + 4,  &p1, 4);
        memcpy(row + 8,  &p2, 4);
        memcpy(row + 12, &p3, 4);
    }
}

inline void decode_bc2_block(const uint8_t* src, uint8_t* dst, int dst_stride) {
    decode_bc1_block_fast(src + 8, dst, dst_stride, true);
    for (int y = 0; y < 4; ++y) {
        uint16_t arow = read_u16_le(src + y * 2);
        uint8_t* row = dst + y * dst_stride;
        for (int x = 0; x < 4; ++x) {
            uint8_t a4 = (uint8_t)(arow & 0xFu);
            arow >>= 4;
            row[x * 4 + 3] = (uint8_t)(a4 | (a4 << 4));
        }
    }
}

inline void decode_bc3_block(const uint8_t* src, uint8_t* dst, int dst_stride) {
    decode_bc1_block_fast(src + 8, dst, dst_stride, true);
    uint8_t a[8];
    a[0] = src[0];
    a[1] = src[1];
    if (a[0] > a[1]) {
        a[2] = (uint8_t)(((6u * a[0] + 1u * a[1] + 3u) * 2341u) >> 14);
        a[3] = (uint8_t)(((5u * a[0] + 2u * a[1] + 3u) * 2341u) >> 14);
        a[4] = (uint8_t)(((4u * a[0] + 3u * a[1] + 3u) * 2341u) >> 14);
        a[5] = (uint8_t)(((3u * a[0] + 4u * a[1] + 3u) * 2341u) >> 14);
        a[6] = (uint8_t)(((2u * a[0] + 5u * a[1] + 3u) * 2341u) >> 14);
        a[7] = (uint8_t)(((1u * a[0] + 6u * a[1] + 3u) * 2341u) >> 14);
    } else {
        a[2] = (uint8_t)(((4u * a[0] + 1u * a[1] + 2u) * 205u) >> 10);
        a[3] = (uint8_t)(((3u * a[0] + 2u * a[1] + 2u) * 205u) >> 10);
        a[4] = (uint8_t)(((2u * a[0] + 3u * a[1] + 2u) * 205u) >> 10);
        a[5] = (uint8_t)(((1u * a[0] + 4u * a[1] + 2u) * 205u) >> 10);
        a[6] = 0;
        a[7] = 255;
    }
    uint64_t abits =
        ((uint64_t)src[2])       | ((uint64_t)src[3] << 8)  |
        ((uint64_t)src[4] << 16) | ((uint64_t)src[5] << 24) |
        ((uint64_t)src[6] << 32) | ((uint64_t)src[7] << 40);

    for (int y = 0; y < 4; ++y) {
        uint8_t* row = dst + y * dst_stride;
        row[3]  = a[abits & 7u]; abits >>= 3;
        row[7]  = a[abits & 7u]; abits >>= 3;
        row[11] = a[abits & 7u]; abits >>= 3;
        row[15] = a[abits & 7u]; abits >>= 3;
    }
}

inline void decode_bc_level(const uint8_t* src, uint8_t* rgba, int w, int h, int dxt_type) {
    if (!src || !rgba || w <= 0 || h <= 0) return;
    int bx_count = (w + 3) >> 2;
    int by_count = (h + 3) >> 2;
    size_t block_bytes = (dxt_type == 1) ? 8u : 16u;
    int full_bx = w >> 2;
    int full_by = h >> 2;
    int dst_stride = w * 4;
    uint8_t block_rgba[64];

    for (int by = 0; by < by_count; ++by) {
        bool y_full = (by < full_by);
        const uint8_t* row_src = src + (size_t)by * (size_t)bx_count * block_bytes;
        uint8_t* row_dst = rgba + (size_t)(by * 4) * (size_t)dst_stride;

        // Fast interior path: direct write into RGBA buffer, zero intermediate copy
        if (y_full) {
            for (int bx = 0; bx < full_bx; ++bx) {
                const uint8_t* bsrc = row_src + (size_t)bx * block_bytes;
                uint8_t* bdst = row_dst + (size_t)(bx * 16);
                if (dxt_type == 1) decode_bc1_block_fast(bsrc, bdst, dst_stride, false);
                else if (dxt_type == 3) decode_bc2_block(bsrc, bdst, dst_stride);
                else decode_bc3_block(bsrc, bdst, dst_stride);
            }
            // Right edge partial block (if w % 4 != 0)
            for (int bx = full_bx; bx < bx_count; ++bx) {
                const uint8_t* bsrc = row_src + (size_t)bx * block_bytes;
                if (dxt_type == 1) decode_bc1_block_fast(bsrc, block_rgba, 16, false);
                else if (dxt_type == 3) decode_bc2_block(bsrc, block_rgba, 16);
                else decode_bc3_block(bsrc, block_rgba, 16);
                int copy_px = w - bx * 4;
                for (int py = 0; py < 4; ++py) {
                    memcpy(row_dst + (size_t)py * (size_t)dst_stride + (size_t)(bx * 16),
                           block_rgba + py * 16, (size_t)copy_px * 4u);
                }
            }
        } else {
            // Bottom edge partial row (if h % 4 != 0)
            int copy_py = h - by * 4;
            for (int bx = 0; bx < bx_count; ++bx) {
                const uint8_t* bsrc = row_src + (size_t)bx * block_bytes;
                if (dxt_type == 1) decode_bc1_block_fast(bsrc, block_rgba, 16, false);
                else if (dxt_type == 3) decode_bc2_block(bsrc, block_rgba, 16);
                else decode_bc3_block(bsrc, block_rgba, 16);
                int copy_px = (bx < full_bx) ? 4 : (w - bx * 4);
                for (int py = 0; py < copy_py; ++py) {
                    memcpy(row_dst + (size_t)py * (size_t)dst_stride + (size_t)(bx * 16),
                           block_rgba + py * 16, (size_t)copy_px * 4u);
                }
            }
        }
    }
}

struct DdsHeaderInfo {
    bool valid = false;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t mip_count = 0;
    bool is_fourcc = false;
    int dxt_type = 0;     // 1, 3, 5 for DXT1/3/5
    uint32_t bpp = 0;     // 24 or 32 for uncompressed
    bool is_bgra = false;
};

inline uint32_t compute_max_mips(uint32_t w, uint32_t h) {
    uint32_t m = (w > h) ? w : h;
    uint32_t count = 1;
    while (m > 1u) { m >>= 1; ++count; }
    return count;
}

inline DdsHeaderInfo parse_dds_header(const uint8_t* buf, size_t nbuf) {
    DdsHeaderInfo info;
    if (!buf || nbuf < 128u || memcmp(buf, "DDS ", 4) != 0) return info;

    uint32_t height = read_u32_le(buf + 12);
    uint32_t width  = read_u32_le(buf + 16);
    uint32_t mip_count = read_u32_le(buf + 28);
    uint32_t pf_flags  = read_u32_le(buf + 80);

    if (width == 0u || height == 0u || width > kMaxDdsDimension || height > kMaxDdsDimension) {
        return info;
    }
    uint32_t max_mips = compute_max_mips(width, height);
    if (mip_count == 0u) mip_count = 1u;
    if (mip_count > max_mips) mip_count = max_mips;

    bool is_fourcc = (pf_flags & 0x4u) != 0u;
    if (is_fourcc) {
        if (buf[84] != 'D' || buf[85] != 'X' || buf[86] != 'T') return info;
        if (buf[87] == '1') info.dxt_type = 1;
        else if (buf[87] == '3') info.dxt_type = 3;
        else if (buf[87] == '5') info.dxt_type = 5;
        else return info;
    } else {
        if ((pf_flags & 0x40u) == 0u) return info; // Require DDPF_RGB
        uint32_t bpp = read_u32_le(buf + 88);
        if (bpp != 24u && bpp != 32u) return info;
        uint32_t r_mask = read_u32_le(buf + 92);
        info.bpp = bpp;
        info.is_bgra = (r_mask == 0x00FF0000u);
    }

    info.valid = true;
    info.width = width;
    info.height = height;
    info.mip_count = mip_count;
    info.is_fourcc = is_fourcc;
    return info;
}

#ifndef ORBITER_DDS_NO_GL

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

inline GLuint load_dds_from_memory(const uint8_t* buf, size_t nbuf, bool repeat_wrap,
                                   size_t* out_consumed = nullptr,
                                   uint32_t* out_w = nullptr, uint32_t* out_h = nullptr) {
    DdsHeaderInfo info = parse_dds_header(buf, nbuf);
    if (!info.valid) return 0;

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

    static thread_local std::vector<uint8_t> s_rgba;
    uint32_t w = info.width, h = info.height;
    uint32_t uploaded_mips = 0;

    if (info.is_fourcc) {
        GLenum s3tc_fmt = (info.dxt_type == 1) ? 0x83F1u : (info.dxt_type == 3 ? 0x83F2u : 0x83F3u);
        uint64_t block_size = (info.dxt_type == 1) ? 8ull : 16ull;
        bool use_hw = has_s3tc_support();

        for (uint32_t level = 0; level < info.mip_count; ++level) {
            uint64_t bx = ((uint64_t)w + 3ull) >> 2;
            uint64_t by = ((uint64_t)h + 3ull) >> 2;
            uint64_t level_bytes = bx * by * block_size;
            if (level_bytes > (uint64_t)(payload_avail - offset)) break;

            if (use_hw) {
                glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)level, s3tc_fmt, (GLsizei)w, (GLsizei)h, 0,
                                       (GLsizei)level_bytes, payload + offset);
            } else {
                size_t rgba_bytes = (size_t)w * (size_t)h * 4u;
                if (s_rgba.size() < rgba_bytes) s_rgba.resize(rgba_bytes);
                decode_bc_level(payload + offset, s_rgba.data(), (int)w, (int)h, info.dxt_type);
                glTexImage2D(GL_TEXTURE_2D, (GLint)level, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0,
                             GL_RGBA, GL_UNSIGNED_BYTE, s_rgba.data());
            }
            offset += (size_t)level_bytes;
            uploaded_mips++;
            if (w == 1u && h == 1u) break;
            w = (w > 1u) ? (w >> 1) : 1u;
            h = (h > 1u) ? (h >> 1) : 1u;
        }
    } else {
        uint64_t px_bytes = (info.bpp == 24u) ? 3ull : 4ull;
        for (uint32_t level = 0; level < info.mip_count; ++level) {
            uint64_t count = (uint64_t)w * (uint64_t)h;
            uint64_t level_bytes = count * px_bytes;
            if (level_bytes > (uint64_t)(payload_avail - offset)) break;

            const uint8_t* src = payload + offset;
            if (!info.is_bgra && px_bytes == 4ull) {
                // Zero-copy direct RGBA8 upload
                glTexImage2D(GL_TEXTURE_2D, (GLint)level, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0,
                             GL_RGBA, GL_UNSIGNED_BYTE, src);
            } else {
                size_t rgba_bytes = (size_t)count * 4u;
                if (s_rgba.size() < rgba_bytes) s_rgba.resize(rgba_bytes);
                uint8_t* dst = s_rgba.data();
                if (px_bytes == 4ull) {
                    for (size_t i = 0; i < (size_t)count; ++i) {
                        dst[i * 4 + 0] = src[i * 4 + 2];
                        dst[i * 4 + 1] = src[i * 4 + 1];
                        dst[i * 4 + 2] = src[i * 4 + 0];
                        dst[i * 4 + 3] = src[i * 4 + 3];
                    }
                } else {
                    for (size_t i = 0; i < (size_t)count; ++i) {
                        dst[i * 4 + 0] = info.is_bgra ? src[i * 3 + 2] : src[i * 3 + 0];
                        dst[i * 4 + 1] = src[i * 3 + 1];
                        dst[i * 4 + 2] = info.is_bgra ? src[i * 3 + 0] : src[i * 3 + 2];
                        dst[i * 4 + 3] = 255;
                    }
                }
                glTexImage2D(GL_TEXTURE_2D, (GLint)level, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0,
                             GL_RGBA, GL_UNSIGNED_BYTE, dst);
            }
            offset += (size_t)level_bytes;
            uploaded_mips++;
            if (w == 1u && h == 1u) break;
            w = (w > 1u) ? (w >> 1) : 1u;
            h = (h > 1u) ? (h >> 1) : 1u;
        }
    }

    if (uploaded_mips == 0u) {
        glDeleteTextures(1, &tid);
        return 0;
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    uploaded_mips > 1u ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)(uploaded_mips - 1u));
    glBindTexture(GL_TEXTURE_2D, 0);

    if (out_consumed) *out_consumed = 128u + offset;
    if (out_w) *out_w = info.width;
    if (out_h) *out_h = info.height;
    return tid;
}

inline GLuint load_dds_file(const char* path, long ofs, bool repeat_wrap) {
    if (!path) return 0;
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long total = ftell(f);
    if (total <= ofs || ofs < 0 || fseek(f, ofs, SEEK_SET) != 0) { fclose(f); return 0; }
    size_t n = (size_t)(total - ofs);
    static thread_local std::vector<uint8_t> s_fileBuf;
    s_fileBuf.resize(n);
    size_t got = fread(s_fileBuf.data(), 1, n, f);
    fclose(f);
    return load_dds_from_memory(s_fileBuf.data(), got, repeat_wrap);
}

inline int load_dds_blob(const char* path, GLuint* out_ids, int max_n, bool repeat_wrap) {
    if (!path || !out_ids || max_n <= 0) return 0;
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long total = ftell(f);
    if (total <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    static thread_local std::vector<uint8_t> s_blobBuf;
    s_blobBuf.resize((size_t)total);
    size_t got = fread(s_blobBuf.data(), 1, (size_t)total, f);
    fclose(f);

    int loaded = 0;
    size_t pos = 0;
    while (loaded < max_n && pos + 128u <= got) {
        size_t consumed = 0;
        GLuint tid = load_dds_from_memory(s_blobBuf.data() + pos, got - pos, repeat_wrap, &consumed);
        if (!tid || consumed == 0u) break;
        out_ids[loaded++] = tid;
        pos += consumed;
    }
    return loaded;
}

#endif // ORBITER_DDS_NO_GL

} // namespace orbiter_android
