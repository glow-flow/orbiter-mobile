#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace orbiter_mission {

enum class MissionId : int {
    FreeFlight = 0,
    QuickPlayFirstFlight = 1, // Cape Canaveral -> 100 km Karman Line
    EmergencyDocking = 2,     // Demo/DG ISS Approach -> Dock in <= 90s
    DeadStickLanding = 3,     // Challenge 4 -> Soft Runway Landing
    LunarHoverHop = 4,        // Brighton Beach -> Climb 150m, travel 500m, land softly
    FuelSaverSprint = 5,      // Cape Canaveral -> Reach 150 km Apogee/Alt with max fuel
    Count = 6
};

enum class MissionStatus : int {
    Inactive = 0,
    Active = 1,
    Completed = 2,
    Failed = 3
};

struct MissionMeta {
    MissionId id;
    const char *title;
    const char *subtitle;
    const char *scenarioPath; // relative to Scenarios/, without .scn
    float timeLimitSec;       // 0 = no hard fail limit
    float parTimeSec;         // target time for full score
};

inline const MissionMeta &GetMissionMeta(MissionId id) {
    static constexpr MissionMeta kMeta[static_cast<int>(MissionId::Count)] = {
        {MissionId::FreeFlight, "Free Flight", "Eksplorasi bebas tanpa batas",
         "Delta-glider/Cape Canaveral", 0.0f, 300.0f},
        {MissionId::QuickPlayFirstFlight, "Misi 1: Tembus 100 km", "Lepas landas & tembus Garis Karman (2-4 mnt)",
         "Delta-glider/Cape Canaveral", 0.0f, 210.0f},
        {MissionId::EmergencyDocking, "90s Emergency Docking", "Rapatkan DeltaGlider ke ISS sebelum waktu habis",
         "Demo/DG ISS Approach", 90.0f, 60.0f},
        {MissionId::DeadStickLanding, "Reentry & Runway Landing", "Kendalikan reentry & mendarat mulus di landasan",
         "Challenges/Challenge 4 - Entry and landing", 0.0f, 360.0f},
        {MissionId::LunarHoverHop, "Lunar Hover Hop", "Terbang 500m di Bulan & mendarat lembut (<2 m/s)",
         "Delta-glider/Brighton Beach", 0.0f, 150.0f},
        {MissionId::FuelSaverSprint, "Fuel-Saver Sprint", "Capai ketinggian 150 km sehemat mungkin",
         "Delta-glider/Cape Canaveral", 300.0f, 210.0f}
    };
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(MissionId::Count)) idx = 0;
    return kMeta[idx];
}

struct MissionTelemetry {
    double simTime = 0.0;
    double altitudeM = 0.0;
    double airspeedMs = 0.0;
    double verticalSpeedMs = 0.0;
    double mainThrottle = 0.0; // 0..1
    double fuelPct = 100.0;    // 0..100
    double gForce = 1.0;
    double pitchDeg = 0.0;
    double dynPressurePa = 0.0;
    double horizontalDistM = 0.0;
    bool groundContact = false;
    bool docked = false;
};

struct MissionScoreResult {
    int score = 0;         // 0..1000
    char rank = 'D';       // S, A, B, C, D
    int stars = 1;         // 1..3
    uint32_t badgeMask = 0;
    float elapsedSec = 0.0f;
    float fuelLeftPct = 0.0f;
    float maxG = 1.0f;
    float touchdownVsMs = 0.0f;
};

constexpr uint32_t kBadgeFeatherTouch  = 1u << 0; // |V_td| <= 1.0 m/s
constexpr uint32_t kBadgeDeltaVMiser   = 1u << 1; // fuelLeft >= 35%
constexpr uint32_t kBadgeVelvetAscent  = 1u << 2; // maxG <= 3.0 G
constexpr uint32_t kBadgeFumesPrayers  = 1u << 3; // completed with fuelLeft < 5%
constexpr uint32_t kBadgeSpeedDemon    = 1u << 4; // elapsed <= 0.85 * parTime

inline double SafeFinite(double v, double fallback = 0.0) {
    return std::isfinite(v) ? v : fallback;
}

inline double LinearScore(double val, double bestVal, double worstVal) {
    val = SafeFinite(val, worstVal);
    if (bestVal < worstVal) {
        if (val <= bestVal) return 1.0;
        if (val >= worstVal) return 0.0;
        return 1.0 - (val - bestVal) / (worstVal - bestVal);
    }
    if (bestVal > worstVal) {
        if (val >= bestVal) return 1.0;
        if (val <= worstVal) return 0.0;
        return (val - worstVal) / (bestVal - worstVal);
    }
    return 1.0;
}

inline char ScoreToRank(int score, bool hardPenalty) {
    if (score >= 900 && !hardPenalty) return 'S';
    if (score >= 780) return 'A';
    if (score >= 640) return 'B';
    if (score >= 480) return 'C';
    return 'D';
}

inline int ScoreToStars(int score, bool hardPenalty) {
    if (score >= 860 && !hardPenalty) return 3;
    if (score >= 660) return 2;
    return 1;
}

inline MissionScoreResult EvaluateMissionScore(
    MissionId id,
    double elapsedSec,
    double fuelLeftPct,
    double maxG,
    double touchdownVsMs,
    bool hardLanding)
{
    MissionScoreResult r{};
    const MissionMeta &meta = GetMissionMeta(id);
    const double t = std::max(0.0, SafeFinite(elapsedSec, meta.parTimeSec));
    const double fuel = std::clamp(SafeFinite(fuelLeftPct, 0.0), 0.0, 100.0);
    const double g = std::max(0.0, SafeFinite(maxG, 1.0));
    const double vtd = std::fabs(SafeFinite(touchdownVsMs, 0.0));

    r.elapsedSec = static_cast<float>(t);
    r.fuelLeftPct = static_cast<float>(fuel);
    r.maxG = static_cast<float>(g);
    r.touchdownVsMs = static_cast<float>(vtd);

    double timeScore = LinearScore(t, meta.parTimeSec, meta.parTimeSec * 1.85);
    double fuelScore = LinearScore(fuel, 45.0, 2.0);
    double gScore    = LinearScore(g, 3.0, 8.5);
    double tdScore   = LinearScore(vtd, 0.8, 6.0);

    double weighted = 0.0;
    switch (id) {
        case MissionId::DeadStickLanding:
        case MissionId::LunarHoverHop:
            weighted = 0.45 * tdScore + 0.25 * fuelScore + 0.15 * gScore + 0.15 * timeScore;
            break;
        case MissionId::EmergencyDocking:
            weighted = 0.50 * timeScore + 0.30 * fuelScore + 0.20 * gScore;
            break;
        case MissionId::FuelSaverSprint:
            weighted = 0.50 * fuelScore + 0.25 * timeScore + 0.25 * gScore;
            break;
        default: // QuickPlayFirstFlight
            weighted = 0.35 * fuelScore + 0.35 * timeScore + 0.30 * gScore;
            break;
    }

    int raw = static_cast<int>(std::lround(std::clamp(weighted, 0.0, 1.0) * 1000.0));
    bool penalty = hardLanding || (vtd > 5.0);
    if (penalty) raw = std::max(0, raw - 150);

    r.score = std::clamp(raw, 0, 1000);
    r.rank = ScoreToRank(r.score, penalty);
    r.stars = ScoreToStars(r.score, penalty);

    if ((id == MissionId::DeadStickLanding || id == MissionId::LunarHoverHop) && vtd <= 1.0)
        r.badgeMask |= kBadgeFeatherTouch;
    if (fuel >= 35.0)
        r.badgeMask |= kBadgeDeltaVMiser;
    if (g <= 3.0)
        r.badgeMask |= kBadgeVelvetAscent;
    if (fuel < 5.0 && !penalty)
        r.badgeMask |= kBadgeFumesPrayers;
    if (t > 1.0 && t <= meta.parTimeSec * 0.85)
        r.badgeMask |= kBadgeSpeedDemon;

    return r;
}

// Compute AMOLED plasma/heat vignette intensity (0..1) from dynamic pressure & speed
inline float ComputeHeatGlowIntensity(double dynPressurePa, double airspeedMs) {
    double q = std::max(0.0, SafeFinite(dynPressurePa, 0.0));
    double v = std::max(0.0, SafeFinite(airspeedMs, 0.0));
    if (v < 900.0 || q < 50.0) return 0.0f;
    double heatProxy = (q * 0.00015) * ((v - 900.0) / 3000.0);
    return static_cast<float>(std::clamp(heatProxy, 0.0, 1.0));
}

// Compute HUD/camera micro-shake intensity (0..1) from throttle, dynamic pressure, and G-force
inline float ComputeShakeIntensity(double mainThrottle, double dynPressurePa, double gForce) {
    double thr = std::clamp(SafeFinite(mainThrottle, 0.0), 0.0, 1.0);
    double q   = std::max(0.0, SafeFinite(dynPressurePa, 0.0));
    double g   = std::max(0.0, SafeFinite(gForce, 1.0));
    double thrShake = thr * 0.22;
    double qShake   = std::clamp(q / 45000.0, 0.0, 0.55);
    double gShake   = std::clamp((g - 2.5) / 6.0, 0.0, 0.45);
    return static_cast<float>(std::clamp(thrShake + qShake + gShake, 0.0, 1.0));
}

struct MissionState {
    MissionId id = MissionId::FreeFlight;
    MissionStatus status = MissionStatus::Inactive;
    int step = 0;
    int totalSteps = 1;
    double startSimTime = -1.0;
    double elapsedSec = 0.0;
    double maxG = 1.0;
    double lastAirborneVs = 0.0;
    double touchdownVs = 0.0;
    bool wasAirborne = false;
    bool reachedApex = false;
    bool prevDocked = false;
    float progress01 = 0.0f;
    const char *objectiveText = "";
    const char *hintText = "";
    const char *failReason = "";
    MissionScoreResult result{};
};

inline void ResetMissionState(MissionState &st, MissionId id) {
    st = MissionState{};
    st.id = id;
    if (id == MissionId::FreeFlight) {
        st.status = MissionStatus::Inactive;
        return;
    }
    st.status = MissionStatus::Active;
    st.step = 0;
    switch (id) {
        case MissionId::QuickPlayFirstFlight:
            st.totalSteps = 4;
            st.objectiveText = "1. Geser throttle MAIN ke 100%";
            st.hintText = "Tarik slider kiri ke atas atau tap MAX";
            break;
        case MissionId::EmergencyDocking:
            st.totalSteps = 2;
            st.objectiveText = "1. Sejajarkan & dekati ISS (< 90 dtk)";
            st.hintText = "Pakai RCS:LIN & tombol FWD/BACK";
            break;
        case MissionId::DeadStickLanding:
            st.totalSteps = 2;
            st.objectiveText = "1. Turun kendalikan reentry ke landasan";
            st.hintText = "Jaga sudut hidung, buka GEAR saat < 1 km";
            break;
        case MissionId::LunarHoverHop:
            st.totalSteps = 3;
            st.objectiveText = "1. Pilih HOVR & naik ke 150 m";
            st.hintText = "Tap MAIN -> HOVR di kiri, lalu gas";
            break;
        case MissionId::FuelSaverSprint:
            st.totalSteps = 3;
            st.objectiveText = "1. Lepas landas & hemat bahan bakar";
            st.hintText = "Pitch +45 deg, kejar 150 km";
            break;
        default:
            st.totalSteps = 1;
            break;
    }
}

// Advance mission state machine; returns true if a step or completion milestone just triggered (for haptic!)
inline bool StepMission(MissionState &st, const MissionTelemetry &t) {
    if (st.status != MissionStatus::Active) return false;

    const double simT = SafeFinite(t.simTime, 0.0);
    if (st.startSimTime < 0.0) {
        st.startSimTime = simT;
        st.prevDocked = t.docked;
    }
    st.elapsedSec = std::max(0.0, simT - st.startSimTime);
    st.maxG = std::max(st.maxG, SafeFinite(t.gForce, 1.0));

    if (!t.groundContact) {
        st.wasAirborne = true;
        st.lastAirborneVs = SafeFinite(t.verticalSpeedMs, 0.0);
    } else if (st.wasAirborne && st.touchdownVs == 0.0) {
        st.touchdownVs = std::fabs(st.lastAirborneVs);
    }

    const MissionMeta &meta = GetMissionMeta(st.id);
    if (meta.timeLimitSec > 0.0f && st.elapsedSec > meta.timeLimitSec) {
        st.status = MissionStatus::Failed;
        st.failReason = "Waktu habis! Coba lagi dengan manuver lebih cepat.";
        return true;
    }

    int prevStep = st.step;
    const double alt = SafeFinite(t.altitudeM, 0.0);
    const double spd = SafeFinite(t.airspeedMs, 0.0);

    switch (st.id) {
        case MissionId::QuickPlayFirstFlight:
            if (st.step == 0) {
                st.progress01 = static_cast<float>(std::clamp(t.mainThrottle, 0.0, 1.0));
                if (t.mainThrottle >= 0.85 || alt >= 25.0) {
                    st.step = 1;
                    st.objectiveText = "2. Tarik hidung naik & lepas landas";
                    st.hintText = "Tarik stick kanan ke bawah saat > 140 m/s";
                }
            }
            if (st.step == 1) {
                st.progress01 = static_cast<float>(std::clamp(alt / 500.0, 0.0, 1.0));
                if (alt >= 500.0 || (!t.groundContact && spd >= 160.0)) {
                    st.step = 2;
                    st.objectiveText = "3. Tembus atmosfer (25 km)";
                    st.hintText = "Pertahankan pitch +35 s.d. +55 deg";
                }
            }
            if (st.step == 2) {
                st.progress01 = static_cast<float>(std::clamp(alt / 25000.0, 0.0, 1.0));
                if (alt >= 25000.0) {
                    st.step = 3;
                    st.objectiveText = "4. Tembus Garis Karman (100 km)!";
                    st.hintText = "Langit menghitam - tahan gas ke 100 km";
                }
            }
            if (st.step == 3) {
                st.progress01 = static_cast<float>(std::clamp(alt / 100000.0, 0.0, 1.0));
                if (alt >= 100000.0) {
                    st.status = MissionStatus::Completed;
                    st.progress01 = 1.0f;
                    st.objectiveText = "ASTRONOT! 100 km Tercapai!";
                    st.result = EvaluateMissionScore(st.id, st.elapsedSec, t.fuelPct, st.maxG, 0.0, false);
                    return true;
                }
            }
            break;

        case MissionId::EmergencyDocking:
            if (st.step == 0) {
                st.progress01 = static_cast<float>(std::clamp(1.0 - (st.elapsedSec / 90.0), 0.0, 1.0));
                if (st.elapsedSec > 5.0) {
                    st.step = 1;
                    st.objectiveText = "2. Kunci docking port ISS!";
                    st.hintText = "Pakai tombol 10% (Fine RCS) saat dekat";
                }
            }
            if (t.docked && (!st.prevDocked || st.elapsedSec > 2.0)) {
                st.status = MissionStatus::Completed;
                st.progress01 = 1.0f;
                st.objectiveText = "HARD CAPTURE! Docking Sukses!";
                st.result = EvaluateMissionScore(st.id, st.elapsedSec, t.fuelPct, st.maxG, 0.0, false);
                return true;
            }
            break;

        case MissionId::DeadStickLanding:
            if (st.step == 0) {
                st.progress01 = static_cast<float>(std::clamp(1.0 - alt / 40000.0, 0.0, 1.0));
                if (alt <= 3000.0) {
                    st.step = 1;
                    st.objectiveText = "2. Buka GEAR (SYS) & mendarat halus";
                    st.hintText = "Jaga V/S < 3 m/s saat roda menyentuh";
                }
            }
            if (st.wasAirborne && t.groundContact && spd < 8.0) {
                bool hard = (st.touchdownVs > 6.5);
                if (st.touchdownVs > 12.0) {
                    st.status = MissionStatus::Failed;
                    st.failReason = "Touchdown terlalu keras (> 12 m/s)!";
                } else {
                    st.status = MissionStatus::Completed;
                    st.progress01 = 1.0f;
                    st.objectiveText = "TOUCHDOWN! Mendarat Selamat!";
                    st.result = EvaluateMissionScore(st.id, st.elapsedSec, t.fuelPct, st.maxG, st.touchdownVs, hard);
                }
                return true;
            }
            break;

        case MissionId::LunarHoverHop:
            if (st.step == 0) {
                st.progress01 = static_cast<float>(std::clamp(alt / 150.0, 0.0, 1.0));
                if (alt >= 150.0) {
                    st.step = 1;
                    st.reachedApex = true;
                    st.objectiveText = "2. Terbang pindah minimal 500 m";
                    st.hintText = "Miringkan hidung perlahan di gravitasi Bulan";
                }
            }
            if (st.step == 1) {
                st.progress01 = static_cast<float>(std::clamp(t.horizontalDistM / 500.0, 0.0, 1.0));
                if (t.horizontalDistM >= 500.0) {
                    st.step = 2;
                    st.objectiveText = "3. Mendarat lembut di permukaan (< 2 m/s)";
                    st.hintText = "Pakai HOVR + HLVL buat rem turun";
                }
            }
            if (st.step == 2 && st.reachedApex && t.groundContact && spd < 3.0) {
                bool hard = (st.touchdownVs > 4.5);
                if (st.touchdownVs > 9.0) {
                    st.status = MissionStatus::Failed;
                    st.failReason = "Benturan keras di Bulan (> 9 m/s)!";
                } else {
                    st.status = MissionStatus::Completed;
                    st.progress01 = 1.0f;
                    st.objectiveText = "LUNAR TOUCHDOWN! Misi Sukses!";
                    st.result = EvaluateMissionScore(st.id, st.elapsedSec, t.fuelPct, st.maxG, st.touchdownVs, hard);
                }
                return true;
            }
            break;

        case MissionId::FuelSaverSprint:
            if (st.step == 0) {
                st.progress01 = static_cast<float>(std::clamp(alt / 1000.0, 0.0, 1.0));
                if (alt >= 1000.0) {
                    st.step = 1;
                    st.objectiveText = "2. Gravity turn hemat ke 75 km";
                    st.hintText = "Jaga pitch +40 deg, hindari drag tinggi";
                }
            }
            if (st.step == 1) {
                st.progress01 = static_cast<float>(std::clamp(alt / 75000.0, 0.0, 1.0));
                if (alt >= 75000.0) {
                    st.step = 2;
                    st.objectiveText = "3. Tembus 150 km dengan sisa fuel maks!";
                    st.hintText = "Matikan MAIN jika momentum cukup";
                }
            }
            if (st.step == 2) {
                st.progress01 = static_cast<float>(std::clamp(alt / 150000.0, 0.0, 1.0));
                if (alt >= 150000.0) {
                    st.status = MissionStatus::Completed;
                    st.progress01 = 1.0f;
                    st.objectiveText = "ORBIT SPRINT SELESAI!";
                    st.result = EvaluateMissionScore(st.id, st.elapsedSec, t.fuelPct, st.maxG, 0.0, false);
                    return true;
                }
            }
            break;

        default:
            break;
    }

    st.prevDocked = t.docked;
    return st.step != prevStep;
}

} // namespace orbiter_mission
