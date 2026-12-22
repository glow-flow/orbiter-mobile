#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include "MissionDirectorLogic.hpp"

namespace orbiter_career {

inline double SanitizeFinite(double v, double fallback = 0.0) {
    return std::isfinite(v) ? v : fallback;
}

inline int RankOrder(char rank) {
    switch (rank) {
        case 'S': return 5;
        case 'A': return 4;
        case 'B': return 3;
        case 'C': return 2;
        case 'D': return 1;
        default:  return 0;
    }
}

// ============================================================================
// 1. Pilot License Progression (5 Tiers)
// ============================================================================
constexpr int kLicenseTierCount = 5;

inline int GetLicenseTier(int xp) {
    if (xp < 0) xp = 0;
    if (xp >= 3000) return 4;
    if (xp >= 1800) return 3;
    if (xp >= 900)  return 2;
    if (xp >= 350)  return 1;
    return 0;
}

inline const char *GetLicenseTitle(int tier) {
    static constexpr const char *kTitles[kLicenseTierCount] = {
        "CADET",
        "SUBORBITAL PILOT",
        "ORBITAL COMMANDER",
        "LUNAR ACE",
        "MISSION LEGEND"
    };
    int idx = std::clamp(tier, 0, kLicenseTierCount - 1);
    return kTitles[idx];
}

inline int GetLicenseMinXp(int tier) {
    static constexpr int kThresholds[kLicenseTierCount] = {0, 350, 900, 1800, 3000};
    int idx = std::clamp(tier, 0, kLicenseTierCount - 1);
    return kThresholds[idx];
}

inline int GetNextLicenseXp(int tier) {
    static constexpr int kNext[kLicenseTierCount] = {350, 900, 1800, 3000, 3000};
    int idx = std::clamp(tier, 0, kLicenseTierCount - 1);
    return kNext[idx];
}

inline float GetLicenseProgress01(int xp) {
    if (xp < 0) xp = 0;
    int tier = GetLicenseTier(xp);
    if (tier >= kLicenseTierCount - 1) return 1.0f;
    int lo = GetLicenseMinXp(tier);
    int hi = GetNextLicenseXp(tier);
    if (hi <= lo) return 1.0f;
    return std::clamp(static_cast<float>(xp - lo) / static_cast<float>(hi - lo), 0.0f, 1.0f);
}

struct MissionReward {
    int xpEarned = 0;
    int creditsEarned = 0;
};

inline MissionReward ComputeMissionReward(char rank, int score, int streak, bool firstClear) {
    MissionReward rw{};
    int clampedScore = std::clamp(score, 0, 1000);
    int clampedStreak = std::clamp(streak, 0, 20);
    int rOrd = RankOrder(rank);
    if (rOrd <= 0) {
        // Participation XP on failed attempts so pilot still learns & progresses slowly
        rw.xpEarned = 25;
        rw.creditsEarned = 10;
        return rw;
    }

    int baseXp = 80 + rOrd * 50 + (clampedScore / 10);
    int streakBonus = clampedStreak * 15;
    int firstBonus = firstClear ? 120 : 0;
    rw.xpEarned = std::clamp(baseXp + streakBonus + firstBonus, 25, 1000);

    int baseCr = 100 + rOrd * 75 + (clampedScore / 5);
    int firstCr = firstClear ? 200 : 0;
    rw.creditsEarned = std::clamp(baseCr + clampedStreak * 20 + firstCr, 10, 2000);
    return rw;
}

// ============================================================================
// 2. Career Contracts (4 Progressive Contracts Mapped to Verified Scenarios)
// ============================================================================
constexpr int kCareerContractCount = 4;

struct CareerContract {
    int id;
    const char *title;
    const char *brief;
    int requiredLicenseTier;
    orbiter_mission::MissionId targetMission;
    char minRank;
    int bonusXp;
    int bonusCredits;
};

inline const CareerContract &GetCareerContract(int idx) {
    static constexpr CareerContract kContracts[kCareerContractCount] = {
        {
            0,
            "Kontrak 1: Ujian Lisensi Suborbital",
            "Tembus 100 km di Cape Canaveral dengan minimal Rank B.",
            0,
            orbiter_mission::MissionId::QuickPlayFirstFlight,
            'B',
            220,
            350
        },
        {
            1,
            "Kontrak 2: Suplai Darurat ISS",
            "Selesaikan Emergency Docking ISS dalam 90 detik minimal Rank B.",
            1,
            orbiter_mission::MissionId::EmergencyDocking,
            'B',
            350,
            600
        },
        {
            2,
            "Kontrak 3: Reentry Tanpa Retak",
            "Mendarat mulus di runway pada tantangan Reentry minimal Rank A.",
            2,
            orbiter_mission::MissionId::DeadStickLanding,
            'A',
            500,
            950
        },
        {
            3,
            "Kontrak 4: Ekspedisi Kargo Bulan",
            "Lakukan Lunar Hover Hop di Brighton Beach dan raih Rank A/S.",
            3,
            orbiter_mission::MissionId::LunarHoverHop,
            'A',
            700,
            1500
        }
    };
    int clamped = std::clamp(idx, 0, kCareerContractCount - 1);
    return kContracts[clamped];
}

inline bool IsContractUnlocked(int contractIdx, int pilotXp) {
    const CareerContract &c = GetCareerContract(contractIdx);
    return GetLicenseTier(pilotXp) >= c.requiredLicenseTier;
}

inline bool IsContractSatisfied(int contractIdx, char achievedRank) {
    const CareerContract &c = GetCareerContract(contractIdx);
    return RankOrder(achievedRank) >= RankOrder(c.minRank);
}

// ============================================================================
// 3. Smart Autopilot Assist (Pure-Math Real-Physics Guidance & Safety Guards)
// ============================================================================
enum class SmartAssistMode : int {
    Off = 0,
    SmartAscent = 1,
    SoftLanding = 2,
    OrbitHold = 3,
    Count = 4
};

inline const char *GetSmartAssistShortLabel(SmartAssistMode mode) {
    switch (mode) {
        case SmartAssistMode::SmartAscent: return "AUTO:ASC";
        case SmartAssistMode::SoftLanding: return "AUTO:LND";
        case SmartAssistMode::OrbitHold:   return "AUTO:ORB";
        default:                           return "AUTO:OFF";
    }
}

struct SmartAssistInput {
    double altitudeM = 0.0;
    double airspeedMs = 0.0;
    double verticalSpeedMs = 0.0;
    double pitchDeg = 0.0;
    double dynPressurePa = 0.0;
    double gForce = 1.0;
    bool groundContact = false;
    bool pilotManualStick = false;
};

struct SmartAssistOutput {
    bool active = false;
    bool applyPitch = false;
    float pitchCmd = 0.0f;          // [-0.65, +0.65]
    bool applyMainThrottle = false;
    double mainThrottle = 0.0;      // [0.0, 1.0]
    bool applyHoverThrottle = false;
    double hoverThrottle = 0.0;     // [0.0, 1.0]
    bool wantHLevel = false;
    bool wantPrograde = false;
    bool wantKillrot = false;
    double targetPitchDeg = 0.0;
    double targetVsMs = 0.0;
    bool maxQGuardActive = false;
};

inline double ComputeGravityTurnTargetPitch(double altitudeM) {
    double alt = std::max(0.0, SanitizeFinite(altitudeM, 0.0));
    if (alt < 2000.0) {
        return 80.0;
    } else if (alt < 20000.0) {
        double t = (alt - 2000.0) / 18000.0;
        return 80.0 - t * 45.0; // 80 -> 35 deg
    } else if (alt < 60000.0) {
        double t = (alt - 20000.0) / 40000.0;
        return 35.0 - t * 20.0; // 35 -> 15 deg
    } else if (alt < 100000.0) {
        double t = (alt - 60000.0) / 40000.0;
        return 15.0 - t * 10.0; // 15 -> 5 deg
    }
    return 0.0;
}

inline SmartAssistOutput ComputeSmartAssist(SmartAssistMode mode, const SmartAssistInput &rawIn) {
    SmartAssistOutput out{};
    if (mode == SmartAssistMode::Off || mode >= SmartAssistMode::Count) {
        return out;
    }

    const double alt  = std::max(0.0, SanitizeFinite(rawIn.altitudeM, 0.0));
    const double vs   = SanitizeFinite(rawIn.verticalSpeedMs, 0.0);
    const double pit  = std::clamp(SanitizeFinite(rawIn.pitchDeg, 0.0), -90.0, 90.0);
    const double dynQ = std::max(0.0, SanitizeFinite(rawIn.dynPressurePa, 0.0));
    const double gF   = std::max(0.0, SanitizeFinite(rawIn.gForce, 1.0));

    out.active = true;

    switch (mode) {
        case SmartAssistMode::SmartAscent: {
            out.targetPitchDeg = ComputeGravityTurnTargetPitch(alt);
            if (!rawIn.pilotManualStick) {
                double err = out.targetPitchDeg - pit;
                if (std::fabs(err) > 1.5) {
                    out.applyPitch = true;
                    out.pitchCmd = static_cast<float>(std::clamp(err * 0.035, -0.65, 0.65));
                }
            }
            // Safe throttle with Max-Q and G-force protection
            out.applyMainThrottle = true;
            if (alt >= 105000.0) {
                // Reached space target altitude -> ease to orbital cruise burn / cut
                out.mainThrottle = 0.0;
                out.wantPrograde = true;
            } else if (dynQ > 42000.0 || gF > 4.2) {
                out.maxQGuardActive = true;
                out.mainThrottle = 0.55;
            } else if (dynQ > 30000.0 || gF > 3.4) {
                out.maxQGuardActive = true;
                out.mainThrottle = 0.78;
            } else {
                out.mainThrottle = 1.0;
            }
            break;
        }

        case SmartAssistMode::SoftLanding: {
            out.wantHLevel = true;
            out.applyHoverThrottle = true;
            if (rawIn.groundContact) {
                // Immediate safe cut on touchdown so vessel never bounces!
                out.targetVsMs = 0.0;
                out.hoverThrottle = 0.0;
                out.wantKillrot = true;
            } else {
                // Gentle altitude-scaled descent rate; final 15m holds -1.5 m/s for Rank S touchdown
                out.targetVsMs = -std::clamp(alt * 0.08, 1.5, 25.0);
                double vsErr = out.targetVsMs - vs; // positive when falling faster than target
                double baseHover = 0.36;            // approximate equilibrium hover bias
                out.hoverThrottle = std::clamp(baseHover + vsErr * 0.09, 0.0, 1.0);
            }
            break;
        }

        case SmartAssistMode::OrbitHold: {
            if (alt >= 40000.0) {
                out.wantPrograde = true;
            } else {
                out.wantHLevel = true;
                out.wantKillrot = true;
            }
            break;
        }

        default:
            out.active = false;
            break;
    }

    return out;
}

} // namespace orbiter_career
