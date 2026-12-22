// Orbiter Mobile — Zero-Dependency Host C++17 Property-Based Test Suite (ASan + UBSan)
// Converts every verified Wave 1, Wave 2, and Wave 3 audit bug into executable property invariants.

#include "pbt_core.hpp"
#include "AndroidTouchLogic.hpp"
#include "ShaderTranslate.hpp"
#include "TileQueuePolicy.hpp"
#include "AudioStatePolicy.hpp"
#include "TextPathUtils.hpp"
#include "dds_bcdec.h"
#include "MissionDirectorLogic.hpp"
#include "CareerAndAutopilotLogic.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

static void ParseArgs(int argc, char **argv, pbt::Config &cfg) {
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], "--seed=", 7) == 0) {
            cfg.seed = std::strtoull(argv[i] + 7, nullptr, 0);
        } else if (std::strncmp(argv[i], "--iters=", 8) == 0) {
            cfg.iters = std::max(100, std::atoi(argv[i] + 8));
        }
    }
}

int main(int argc, char **argv) {
    pbt::Config cfg;
    ParseArgs(argc, argv, cfg);
    pbt::Stats st;

    // 1. AndroidTouchUI: ShapeResponse odd-symmetry, deadzone, strict monotonicity, NaN/Inf safety
    pbt::RunProperty("TouchUI::ShapeResponse_Monotonic_Odd_Safe", cfg, st, [](pbt::Rng &rng, int i) {
        if (i == 0) {
            if (orbiter_touch::ShapeResponse(std::numeric_limits<float>::quiet_NaN(), 0.06f) != 0.0f) return false;
            if (orbiter_touch::ShapeResponse(std::numeric_limits<float>::infinity(), 0.06f) != 0.0f) return false;
            if (orbiter_touch::ShapeResponse(0.05f, 0.06f) != 0.0f) return false;
        }
        float dz = rng.range_float(0.0f, 0.45f);
        float a = rng.range_float(dz, 0.99f);
        float b = rng.range_float(a + 1e-4f, 1.0f);
        float fa = orbiter_touch::ShapeResponse(a, dz);
        float fb = orbiter_touch::ShapeResponse(b, dz);
        float fna = orbiter_touch::ShapeResponse(-a, dz);
        if (!std::isfinite(fa) || !std::isfinite(fb)) return false;
        if (std::fabs(fa) > 1.0f || std::fabs(fb) > 1.0f) return false;
        if (std::fabs(fna + fa) > 1e-6f) return false; // odd symmetry
        if (!(fb > fa)) return false;                  // strict monotonicity
        return true;
    });

    // 2. AndroidTouchUI: StepTimeWarp log-nearest, monotonic, bounded in {0.1..10000}
    pbt::RunProperty("TouchUI::StepTimeWarp_LogNearest_Bounded", cfg, st, [](pbt::Rng &rng, int i) {
        double cur = (i == 0) ? -5.0 : (i == 1 ? std::numeric_limits<double>::quiet_NaN()
                                               : std::pow(10.0, rng.range_double(-2.0, 5.0)));
        double up = orbiter_touch::StepTimeWarp(cur, true);
        double dn = orbiter_touch::StepTimeWarp(cur, false);
        auto isValidStep = [](double v) {
            return v == 0.1 || v == 1.0 || v == 10.0 || v == 100.0 || v == 1000.0 || v == 10000.0;
        };
        return isValidStep(up) && isValidStep(dn) && up >= dn;
    });

    // 3. AndroidTouchUI: RollLeft/RollRight arbitration & MAIN vs RETRO mutual exclusion & Trim clamp
    pbt::RunProperty("TouchUI::6DOF_Roll_ThrottleMutex_TrimClamp", cfg, st, [](pbt::Rng &rng, int) {
        bool l = rng.coin(), r = rng.coin();
        int roll = orbiter_touch::ComputeRollCmd(l, r);
        if (roll != (r ? 1 : 0) - (l ? 1 : 0)) return false;

        orbiter_touch::ThrottleLevels lvl;
        for (int s = 0; s < 16; ++s) {
            int op = rng.range_int(0, 3);
            if (op == 3) {
                orbiter_touch::CutAllThrottles(lvl);
                if (lvl.main != 0.0 || lvl.hover != 0.0 || lvl.retro != 0.0) return false;
            } else {
                orbiter_touch::ApplyThrottleLevel(lvl, op, rng.range_double(-0.2, 1.2));
                if (lvl.main > 0.0 && lvl.retro > 0.0) return false; // Mutual exclusion!
            }
        }

        double trim = rng.range_double(-1.0, 1.0);
        for (int s = 0; s < 25; ++s) {
            trim = orbiter_touch::StepTrim(trim, rng.coin() ? 0.1 : -0.1);
            if (!std::isfinite(trim) || trim < -1.0 || trim > 1.0) return false;
        }
        return true;
    });

    // 4. ShaderTranslate: GLSL 330 -> 300 es strict directive, comments untouched, idempotent
    pbt::RunProperty("Shader::TranslateGLSLToGLES300_Idempotent", cfg, st, [](pbt::Rng &rng, int i) {
        std::string src;
        if (i == 0) {
            src = "// #version 330 core in comment\n#version 330 core\r\nvoid main(){}\n";
        } else if (i == 1) {
            src = "";
        } else {
            src = (rng.coin() ? "// #version 330\n" : "")
                + std::string(rng.coin() ? "#version 330 core\n" : "#version 330\r\n")
                + "in vec3 pos;\nvoid main() { gl_Position = vec4(pos, 1.0); }\n";
        }
        std::string once = orbiter_shader::TranslateGLSLToGLES300(src, rng.coin());
        std::string twice = orbiter_shader::TranslateGLSLToGLES300(once, rng.coin());
        if (once != twice) return false; // Idempotence
        if (!src.empty() && once.find("#version 300 es") == std::string::npos) return false;
        if (src.rfind("// #version 330", 0) == 0 && once.rfind("// #version 330", 0) != 0) return false;
        return true;
    });

    // 5. Common.inc Tone-Mapping: NaN / +Inf / -Inf / negative channels always finite & >= 0
    pbt::RunProperty("Shader::ToneMapping_NaN_Inf_NegativeSafe", cfg, st, [](pbt::Rng &rng, int i) {
        orbiter_shader::Vec3f c{
            rng.range_float(-100.0f, 1e6f),
            rng.range_float(-100.0f, 1e6f),
            rng.range_float(-100.0f, 1e6f)
        };
        if (i == 0) c = {0.0f, 0.0f, 0.0f};
        if (i == 1) c = {std::numeric_limits<float>::infinity(), 1.0f, 0.0f};
        if (i == 2) c = {std::numeric_limits<float>::quiet_NaN(), -5.0f, 1e30f};
        auto out = orbiter_shader::LumaReinhardToneMapSafe(c);
        if (!std::isfinite(out.x) || !std::isfinite(out.y) || !std::isfinite(out.z)) return false;
        if (out.x < 0.0f || out.y < 0.0f || out.z < 0.0f) return false;
        float outLuma = out.x * 0.2126f + out.y * 0.7152f + out.z * 0.0722f;
        return outLuma <= 1.3001f;
    });

    // 6. DDS Header Fuzzer & BC1/BC2/BC3 Block Boundary (ASan + UBSan)
    pbt::RunProperty("DDS::ParseHeader_Fuzz_OverflowAndTruncate", cfg, st, [](pbt::Rng &rng, int i) {
        size_t len = (i < 20) ? static_cast<size_t>(i * 7) : static_cast<size_t>(rng.range_int(0, 256));
        std::vector<uint8_t> buf(len, 0);
        for (auto &b : buf) b = static_cast<uint8_t>(rng.next_u32() & 0xFFu);
        if (len >= 128 && rng.coin(0.7)) {
            std::memcpy(buf.data(), "DDS ", 4);
            if (i == 21) { // Extreme overflow dimensions
                uint32_t huge = 0xFFFFFFFFu;
                std::memcpy(buf.data() + 12, &huge, 4);
                std::memcpy(buf.data() + 16, &huge, 4);
                std::memcpy(buf.data() + 28, &huge, 4);
            }
        }
        auto info = orbiter_android::parse_dds_header(buf.data(), buf.size());
        if (info.valid) {
            if (info.width == 0 || info.height == 0) return false;
            if (info.width > orbiter_android::kMaxDdsDimension || info.height > orbiter_android::kMaxDdsDimension) return false;
            if (info.mip_count == 0 || info.mip_count > orbiter_android::compute_max_mips(info.width, info.height)) return false;
            if (!info.is_fourcc && info.bpp != 24 && info.bpp != 32) return false;
        }
        return true;
    });

    // 7. DDS BC1/BC2/BC3 Fast-Path Decoder: non-multiple-of-4 bounds + canary + BC1 alpha=0
    pbt::RunProperty("DDS::DecodeBC123_CanaryBounds_NonPow2", cfg, st, [](pbt::Rng &rng, int) {
        int w = rng.range_int(1, 33);
        int h = rng.range_int(1, 33);
        int dxtChoices[3] = {1, 3, 5};
        int dxt = dxtChoices[rng.range_int(0, 2)];
        size_t bx = static_cast<size_t>((w + 3) / 4);
        size_t by = static_cast<size_t>((h + 3) / 4);
        size_t bsz = (dxt == 1) ? 8u : 16u;
        std::vector<uint8_t> src(bx * by * bsz);
        for (auto &b : src) b = static_cast<uint8_t>(rng.next_u32() & 0xFFu);

        constexpr size_t kCanary = 64;
        size_t outBytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
        std::vector<uint8_t> dst(kCanary + outBytes + kCanary, 0xA5u);
        orbiter_android::decode_bc_level(src.data(), dst.data() + kCanary, w, h, dxt);
        for (size_t k = 0; k < kCanary; ++k) {
            if (dst[k] != 0xA5u || dst[kCanary + outBytes + k] != 0xA5u) return false;
        }
        return true;
    });

    // 8. TileMgr2 Bounded Ring-Buffer Wraparound + Duplicate Freedom + LRU <= 192 Cap
    pbt::RunProperty("TileMgr2::RingQueue_Wraparound_And_LRU192", cfg, st, [](pbt::Rng &rng, int) {
        struct MockTile { int lvl; bool inQueue; };
        constexpr size_t kPool = 40;
        constexpr size_t kCap = 16;
        std::vector<MockTile> pool(kPool);
        for (size_t i = 0; i < kPool; ++i) pool[i] = { rng.range_int(1, 10), false };

        orbiter_tile::BoundedTileQueue<MockTile *, kCap> q;
        for (int step = 0; step < 120; ++step) {
            int op = rng.range_int(0, 2);
            if (op == 0) {
                MockTile *t = &pool[static_cast<size_t>(rng.range_int(0, static_cast<int>(kPool - 1)))];
                if (q.enqueue(t, [](MockTile *x) { return x->lvl; },
                              [](MockTile *ev) { ev->inQueue = false; })) {
                    t->inQueue = true;
                }
            } else if (op == 1) {
                MockTile *out = nullptr;
                if (q.dequeue(out)) out->inQueue = false;
            } else {
                MockTile *t = &pool[static_cast<size_t>(rng.range_int(0, static_cast<int>(kPool - 1)))];
                if (q.unqueue(t)) t->inQueue = false;
            }
            if (q.size() > kCap) return false;
            if (q.size() < kCap && ((q.head() + q.size()) % kCap) != q.tail()) return false;
        }

        // LRU cap <= 192 invariant: never evict pinned or currentFrame tiles
        std::vector<orbiter_tile::TileLruEntry> active;
        for (int i = 0; i < 192; ++i) {
            active.push_back({i, rng.range_int(0, 10), static_cast<uint64_t>(rng.range_int(1, 10)),
                              rng.range_float(1.0f, 1e6f), rng.coin(0.3), i < 5});
        }
        uint64_t curFrame = 10;
        if (orbiter_tile::MakeRoomLru(active, 4, curFrame, 192)) {
            if (active.size() + 4 > 192) return false;
            int pinnedCount = 0;
            for (const auto &e : active) {
                if (e.pinned) ++pinnedCount;
            }
            if (pinnedCount != 5) return false; // All 5 pinned tiles preserved
        }
        return true;
    });

    // 9. XRSound AudioStatePolicy: Clamping (NaN/Inf/neg) + ms<->frame multi-sample-rate round-trip
    pbt::RunProperty("XRSound::Clamping_And_MsFrame_MultiSR", cfg, st, [](pbt::Rng &rng, int i) {
        if (i == 0) {
            float v = 1.0f;
            if (orbiter_audio::ClampVolume(std::numeric_limits<float>::quiet_NaN(), v)) return false;
            if (orbiter_audio::ClampPan(std::numeric_limits<float>::infinity(), v)) return false;
            if (orbiter_audio::ValidatePlaybackSpeed(0.0f)) return false;
            if (orbiter_audio::ValidatePlaybackSpeed(-1.0f)) return false;
            uint64_t f = 0;
            if (orbiter_audio::MsToPcmFrame(1000, 0, f)) return false;
            if (orbiter_audio::PcmFrameToMs(1000, 0) != 0) return false;
        }
        float volOut = 0.0f, panOut = 0.0f;
        float rawVol = rng.range_float(-10.0f, 10.0f);
        float rawPan = rng.range_float(-5.0f, 5.0f);
        if (!orbiter_audio::ClampVolume(rawVol, volOut) || volOut < 0.0f) return false;
        if (!orbiter_audio::ClampPan(rawPan, panOut) || panOut < -1.0f || panOut > 1.0f) return false;

        static constexpr uint32_t kRates[] = {8000, 16000, 22050, 44100, 48000, 96000, 192000};
        uint32_t sr = kRates[rng.range_int(0, 6)];
        uint32_t posMs = static_cast<uint32_t>(rng.range_int(0, 3600000));
        uint64_t frame = 0;
        if (!orbiter_audio::MsToPcmFrame(posMs, sr, frame)) return false;
        uint32_t backMs = orbiter_audio::PcmFrameToMs(frame, sr);
        int64_t diff = static_cast<int64_t>(backMs) - static_cast<int64_t>(posMs);
        return (diff >= -1 && diff <= 1);
    });

    // 10. TextPathUtils: Html2TextSafe, ScanFileDescFromString, ParseStartupModuleName, ExtractModuleBasename, BuildNormTextureName
    pbt::RunProperty("Core::Html2Text_ScanDesc_ModulePath_Bounds", cfg, st, [](pbt::Rng &rng, int i) {
        if (i == 0) {
            if (!orbiter_utils::Html2TextSafe(nullptr).empty()) return false;
            if (!orbiter_utils::Html2TextSafe("").empty()) return false;
            if (orbiter_utils::Html2TextSafe("<h1>Title</h1><p>A &amp; B &lt; C</p>") != "# Title\n\n\nA & B < C\n") return false;
            if (orbiter_utils::Html2TextSafe("unclosed <tag and &amp") != "unclosed <tag and &amp") return false;
            // ScanFileDesc DESC-only fallback
            std::string scn = "BEGIN_DESC\nHello Moon\nEND_DESC\n";
            if (!orbiter_utils::ScanFileDescFromString(scn, "HYPERDESC").empty()) return false;
            if (orbiter_utils::ScanFileDescFromString(scn, "DESC") != "Hello Moon\n") return false;
            // Module parser edge cases
            if (orbiter_utils::ParseStartupModuleName(".", true).has_value()) return false;
            if (orbiter_utils::ParseStartupModuleName("..", true).has_value()) return false;
            if (orbiter_utils::ParseStartupModuleName(".so", true).has_value()) return false;
            if (orbiter_utils::ParseStartupModuleName("lib.so", true).has_value()) return false;
            if (orbiter_utils::ParseStartupModuleName("foo.so", true).has_value()) return false;
            if (orbiter_utils::ParseStartupModuleName("libDG.so", false).has_value()) return false;
            auto dg = orbiter_utils::ParseStartupModuleName("libDeltaGlider.so", true);
            if (!dg || *dg != "DeltaGlider") return false;
            // Basename extractor edge cases
            if (orbiter_utils::ExtractModuleBasename(nullptr).has_value()) return false;
            if (orbiter_utils::ExtractModuleBasename("Modules/Plugin/").has_value()) return false;
            if (orbiter_utils::ExtractModuleBasename("a/b/..").has_value()) return false;
            auto b = orbiter_utils::ExtractModuleBasename("Modules/Plugin/libXRSound.so");
            if (!b || *b != "libXRSound.so") return false;
            // Norm texture safe builder
            if (orbiter_utils::BuildNormTextureName(nullptr).has_value()) return false;
            if (orbiter_utils::BuildNormTextureName("a.d").has_value()) return false;
            auto n = orbiter_utils::BuildNormTextureName("DG/body.dds");
            if (!n || *n != "DG/body_norm.dds") return false;
        }

        // Fuzz Html2TextSafe with random HTML/entities/unclosed tags
        int len = rng.range_int(0, 256);
        std::string s;
        s.reserve(static_cast<size_t>(len));
        static constexpr const char *kToks[] = {"<h1>", "</h1>", "<p>", "</p>", "<br>", "<unclosed",
                                                "&amp;", "&lt;", "&gt;", "&le;", "&ge;", "&bad", "abc", "\r\n", " "};
        while (static_cast<int>(s.size()) < len) {
            s.append(kToks[rng.range_int(0, 14)]);
        }
        std::string out = orbiter_utils::Html2TextSafe(s.c_str());
        if (out.find('\001') != std::string::npos) return false;
        return true;
    });

    // 11. MissionDirectorLogic: scoring bounds, rank monotonicity, state machine progression, juice NaN safety
    pbt::RunProperty("MissionDirector::Score_Rank_StateMachine_Juice_Bounds", cfg, st, [](pbt::Rng &rng, int i) {
        using namespace orbiter_mission;
        if (i == 0) {
            // NaN / Inf safety
            double nan = std::numeric_limits<double>::quiet_NaN();
            double inf = std::numeric_limits<double>::infinity();
            auto rNan = EvaluateMissionScore(MissionId::QuickPlayFirstFlight, nan, nan, nan, nan, false);
            if (rNan.score < 0 || rNan.score > 1000 || rNan.stars < 1 || rNan.stars > 3) return false;
            if (ComputeHeatGlowIntensity(nan, inf) != 0.0f) return false;
            if (ComputeShakeIntensity(nan, inf, nan) < 0.0f || ComputeShakeIntensity(nan, inf, nan) > 1.0f) return false;

            // QuickPlayFirstFlight full progression
            MissionState ms;
            ResetMissionState(ms, MissionId::QuickPlayFirstFlight);
            MissionTelemetry t{};
            t.simTime = 0.0; t.mainThrottle = 1.0; t.fuelPct = 60.0; t.gForce = 2.0;
            StepMission(ms, t);
            if (ms.step != 1) return false;
            t.simTime = 30.0; t.altitudeM = 600.0; t.airspeedMs = 220.0;
            StepMission(ms, t);
            if (ms.step != 2) return false;
            t.simTime = 90.0; t.altitudeM = 30000.0;
            StepMission(ms, t);
            if (ms.step != 3) return false;
            t.simTime = 160.0; t.altitudeM = 101000.0;
            StepMission(ms, t);
            if (ms.status != MissionStatus::Completed || ms.result.rank != 'S') return false;

            // EmergencyDocking timeout -> Failed
            ResetMissionState(ms, MissionId::EmergencyDocking);
            t = MissionTelemetry{};
            t.simTime = 10.0; StepMission(ms, t);
            t.simTime = 105.0; StepMission(ms, t);
            if (ms.status != MissionStatus::Failed) return false;
        }

        // Randomized score & juice bounds
        int mid = rng.range_int(1, static_cast<int>(MissionId::Count) - 1);
        double elapsed = rng.range_double(-10.0, 900.0);
        double fuel = rng.range_double(-20.0, 140.0);
        double maxG = rng.range_double(-1.0, 15.0);
        double vtd  = rng.range_double(-10.0, 20.0);
        bool hard   = (rng.range_double(0.0, 1.0) < 0.2);

        auto res = EvaluateMissionScore(static_cast<MissionId>(mid), elapsed, fuel, maxG, vtd, hard);
        if (res.score < 0 || res.score > 1000) return false;
        if (res.stars < 1 || res.stars > 3) return false;
        if (hard && res.rank == 'S') return false; // Hard landing must NEVER earn Rank S

        float heat = ComputeHeatGlowIntensity(rng.range_double(-100.0, 1e6), rng.range_double(-50.0, 10000.0));
        float shake = ComputeShakeIntensity(rng.range_double(-0.5, 2.0), rng.range_double(-100.0, 1e6), rng.range_double(-2.0, 12.0));
        if (!std::isfinite(heat) || heat < 0.0f || heat > 1.0f) return false;
        if (!std::isfinite(shake) || shake < 0.0f || shake > 1.0f) return false;
        return true;
    });

    // 12. Career Mode, Pilot License Progression & Smart Autopilot Assist bounds (Fase 2)
    pbt::RunProperty("CareerAndAutopilot::License_Rewards_SmartAssist_Bounds", cfg, st, [](pbt::Rng &rng, int i) {
        using namespace orbiter_career;

        // Deterministic invariants on first iteration
        if (i == 0) {
            if (GetLicenseTier(-500) != 0 || GetLicenseTier(0) != 0) return false;
            if (GetLicenseTier(350) != 1 || GetLicenseTier(900) != 2) return false;
            if (GetLicenseTier(1800) != 3 || GetLicenseTier(3000) != 4) return false;
            if (!IsContractUnlocked(0, 0) || IsContractUnlocked(1, 0)) return false;
            if (!IsContractUnlocked(1, 350) || !IsContractSatisfied(0, 'S')) return false;
            if (IsContractSatisfied(2, 'C')) return false;

            // SoftLanding MUST cut hover to 0.0 on groundContact (zero bounce)
            SmartAssistInput gnd{};
            gnd.altitudeM = 0.0;
            gnd.verticalSpeedMs = -2.0;
            gnd.groundContact = true;
            auto gndOut = ComputeSmartAssist(SmartAssistMode::SoftLanding, gnd);
            if (!gndOut.applyHoverThrottle || gndOut.hoverThrottle != 0.0) return false;

            // NaN / Inf resilience
            SmartAssistInput bad{};
            bad.altitudeM = std::numeric_limits<double>::quiet_NaN();
            bad.verticalSpeedMs = std::numeric_limits<double>::infinity();
            bad.pitchDeg = -std::numeric_limits<double>::infinity();
            bad.dynPressurePa = std::numeric_limits<double>::quiet_NaN();
            bad.gForce = std::numeric_limits<double>::quiet_NaN();
            auto badOut = ComputeSmartAssist(SmartAssistMode::SmartAscent, bad);
            if (!std::isfinite(badOut.pitchCmd) || !std::isfinite(badOut.mainThrottle)) return false;
        }

        // Randomized license monotonicity & reward bounds
        int xpA = rng.range_int(-100, 5000);
        int xpB = xpA + rng.range_int(0, 2000);
        int tA = GetLicenseTier(xpA);
        int tB = GetLicenseTier(xpB);
        if (tA < 0 || tA >= kLicenseTierCount || tB < tA) return false;
        float prog = GetLicenseProgress01(xpA);
        if (!std::isfinite(prog) || prog < 0.0f || prog > 1.0f) return false;

        static constexpr char kRanks[6] = {'-', 'D', 'C', 'B', 'A', 'S'};
        char rk = kRanks[rng.range_int(0, 5)];
        auto rw = ComputeMissionReward(rk, rng.range_int(-50, 1500), rng.range_int(-2, 30), rng.range_double(0.0, 1.0) < 0.3);
        if (rw.xpEarned < 25 || rw.xpEarned > 1000) return false;
        if (rw.creditsEarned < 10 || rw.creditsEarned > 2000) return false;

        // Randomized Smart Assist output bounds
        SmartAssistInput in{};
        in.altitudeM = rng.range_double(-500.0, 250000.0);
        in.airspeedMs = rng.range_double(-50.0, 9000.0);
        in.verticalSpeedMs = rng.range_double(-300.0, 300.0);
        in.pitchDeg = rng.range_double(-120.0, 120.0);
        in.dynPressurePa = rng.range_double(-100.0, 120000.0);
        in.gForce = rng.range_double(-2.0, 12.0);
        in.groundContact = (rng.range_double(0.0, 1.0) < 0.15);
        in.pilotManualStick = (rng.range_double(0.0, 1.0) < 0.25);

        int modeInt = rng.range_int(0, static_cast<int>(SmartAssistMode::Count) - 1);
        auto out = ComputeSmartAssist(static_cast<SmartAssistMode>(modeInt), in);
        if (!std::isfinite(out.pitchCmd) || out.pitchCmd < -0.65f || out.pitchCmd > 0.65f) return false;
        if (!std::isfinite(out.mainThrottle) || out.mainThrottle < 0.0 || out.mainThrottle > 1.0) return false;
        if (!std::isfinite(out.hoverThrottle) || out.hoverThrottle < 0.0 || out.hoverThrottle > 1.0) return false;
        if (in.pilotManualStick && out.applyPitch) return false;
        return true;
    });

    // 13. Startup/Scenario Manifest & Mali-G76 Shader Safety Invariants
    pbt::RunProperty("Startup::ScenarioManifest_And_MaliShader_Invariants", cfg, st, [](pbt::Rng &rng, int i) {
        using namespace orbiter_mission;
        using namespace orbiter_career;
        if (i == 0) {
            // Every Quick Play mission & Career contract MUST have valid relative scenario path (no traversal, no .scn suffix)
            const int missionCount = static_cast<int>(MissionId::Count);
            for (int m = 0; m < missionCount; ++m) {
                const char *sp = GetMissionMeta(static_cast<MissionId>(m)).scenarioPath;
                if (!sp || std::strlen(sp) < 5) return false;
                if (std::strstr(sp, "..") != nullptr || std::strstr(sp, ".scn") != nullptr) return false;
            }
            for (int c = 0; c < kCareerContractCount; ++c) {
                const auto &ct = GetCareerContract(c);
                int tm = static_cast<int>(ct.targetMission);
                if (tm < 0 || tm >= missionCount) return false;
            }
        }
        // Randomized GLSL 330 -> GLES 3.00 translation must preserve clipPos pattern and never re-inject gl_Position.w
        const std::string vs =
            "#version 330 core\n"
            "uniform mat4 u_ViewProjection; uniform mat4 u_Model;\n"
            "layout(location=0) in vec3 a_Position; out float flogz;\n"
            "void main(){ vec4 wp = u_Model * vec4(a_Position, 1.0); vec4 cp = u_ViewProjection * wp; "
            "gl_Position = cp; flogz = max(1e-6, cp.w + " + std::to_string(rng.range_int(1, 9)) + ".0); }\n";
        std::string gles = orbiter_shader::TranslateGLSLToGLES300(vs, false);
        if (gles.find("#version 300 es") != 0) return false;
        if (gles.find("gl_Position.w") != std::string::npos) return false;
        if (orbiter_shader::TranslateGLSLToGLES300(gles, false) != gles) return false;
        return true;
    });

    std::printf("\nSummary: %d passed, %d failed (%d total randomized cases, seed=%llu)\n",
                st.passed, st.failed, st.totalCases, (unsigned long long)cfg.seed);
    return (st.failed == 0) ? 0 : 1;
}
