#ifdef __ANDROID__

#include "AndroidTouchUI.h"
#include "AndroidTouchLogic.hpp"
#include "MissionDirectorLogic.hpp"
#include "CareerAndAutopilotLogic.hpp"
#include <SDL.h>
#include <jni.h>
#include "GUIManager.h"
#include "Orbiter.h"
#include "OrbiterAPI.h"
#include "VesselAPI.h"
#include <imgui/imgui.h>
#include <android/log.h>
#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

extern Orbiter *g_pOrbiter;

namespace AndroidTouchUI {

namespace {

constexpr const char *LOG_TAG = "OrbiterTouchUI";

struct Rect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    bool Contains(float px, float py) const {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
    ImVec2 Min() const { return ImVec2(x, y); }
    ImVec2 Max() const { return ImVec2(x + w, y + h); }
    ImVec2 Center() const { return ImVec2(x + w * 0.5f, y + h * 0.5f); }
};

enum class FingerRole {
    None,
    World,
    ImGui,
    ThrottleSlider,
    VirtualStick,
    RollLeft,
    RollRight,
    HudButton
};

struct FingerTrack {
    bool active = false;
    SDL_FingerID id = 0;
    float startX = 0.0f;
    float startY = 0.0f;
    float x = 0.0f;
    float y = 0.0f;
    FingerRole role = FingerRole::None;
    bool draggingCamera = false;
    bool wasInPinch = false;
};

constexpr int MAX_FINGERS = 6;
FingerTrack g_fingers[MAX_FINGERS];

bool g_pinchActive = false;
float g_lastPinchDist = 0.0f;
bool g_shouldClose = false;
bool g_overlayVisible = true;
bool g_sysDrawerOpen = false;
bool g_fineRcs = false;
bool g_wheelBrake = false;
bool g_gamepadSubsysInit = false;
SDL_GameController *g_controller = nullptr;

// Edge-trigger tracking so neutral gamepad sticks/triggers never clobber autopilot navmodes
bool g_gamepadAttActive = false;
bool g_r2Active = false;
bool g_l2Active = false;

// Virtual stick & throttle state (dual-thumb native multi-touch)
float g_stickX = 0.0f;
float g_stickY = 0.0f;
bool g_stickActive = false;
int g_rollCmd = 0;      // -1 left/back, 0 none, +1 right/fwd
int g_throttleMode = 0; // 0 = Main, 1 = Hover, 2 = Retro
bool g_wasStickOrRoll = false;
bool g_bgAutoPaused = false;

// Computed ergonomic HUD layout for current screen resolution (409 PPI RN10S friendly)
struct HudLayout {
    float screenW = 1920.0f;
    float screenH = 1080.0f;
    float uiScale = 1.8f;

    Rect btnToggle; // HIDE / CTRL
    Rect btnSys;    // SYS drawer toggle
    Rect btnAuto;   // Smart Autopilot Assist cycle pill (Fase 2)

    // Top bar buttons
    static constexpr int TOP_BTN_COUNT = 12;
    Rect topBtns[TOP_BTN_COUNT];

    // Left throttle cluster
    Rect thrPanel;
    Rect thrModeBtn;
    Rect thrSlider;
    Rect thrMaxBtn;
    Rect thrCutBtn;

    // Right virtual stick cluster
    Rect stickPanel;
    Rect rollLeftBtn;
    Rect rollRightBtn;
    Rect fineBtn;
    Rect stickPad;

    // SYS drawer buttons (when open)
    static constexpr int SYS_BTN_COUNT = 8;
    Rect sysPanel;
    Rect sysBtns[SYS_BTN_COUNT];
};

HudLayout g_layout;

// --- MVP Fase 1: Mission Director, Progress Persistence & Haptic Juice ---
orbiter_mission::MissionState g_mission;
bool g_progressLoaded = false;
int g_bestScore[static_cast<int>(orbiter_mission::MissionId::Count)] = {0};
char g_bestRank[static_cast<int>(orbiter_mission::MissionId::Count)] = {'-', '-', '-', '-', '-', '-'};
int g_pilotStreak = 0;
int g_pilotXp = 0;
int g_pilotCredits = 0;
bool g_contractClaimed[orbiter_career::kCareerContractCount] = {false, false, false, false};
orbiter_career::MissionReward g_lastReward{};
const char *g_lastContractCleared = nullptr;
orbiter_career::SmartAssistMode g_smartAssistMode = orbiter_career::SmartAssistMode::Off;
bool g_smartAssistAppliedPitch = false;
bool g_missionResultRecorded = false;
bool g_debriefDismissed = false;
bool g_hasStartPos = false;
VECTOR3 g_startGlobalPos = {0.0, 0.0, 0.0};
double g_prevThrottle = 0.0;
bool g_prevGround = true;
Uint32 g_lastHapticTicks = 0;

void TriggerHaptic(int durationMs, int amplitude) {
    Uint32 now = SDL_GetTicks();
    if (now - g_lastHapticTicks < 80u) return;
    g_lastHapticTicks = now;

    JNIEnv *env = reinterpret_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
    if (!env) return;
    jclass cls = env->FindClass("com/orbiter/mobile/OrbiterActivity");
    if (!cls) {
        env->ExceptionClear();
        return;
    }
    jmethodID mid = env->GetStaticMethodID(cls, "triggerHaptic", "(II)V");
    if (mid) {
        env->CallStaticVoidMethod(cls, mid, static_cast<jint>(durationMs), static_cast<jint>(amplitude));
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
}

void LoadProgressOnce() {
    if (g_progressLoaded) return;
    g_progressLoaded = true;
    FILE *fp = std::fopen("orbiter_mobile_progress.txt", "r");
    if (!fp) return;
    char line[128];
    while (std::fgets(line, sizeof(line), fp)) {
        int id = 0, sc = 0;
        char rk = '-';
        if (std::sscanf(line, "streak=%d", &g_pilotStreak) == 1) continue;
        if (std::sscanf(line, "xp=%d", &g_pilotXp) == 1) {
            g_pilotXp = std::max(0, g_pilotXp);
            continue;
        }
        if (std::sscanf(line, "credits=%d", &g_pilotCredits) == 1) {
            g_pilotCredits = std::max(0, g_pilotCredits);
            continue;
        }
        if (std::sscanf(line, "c%d=%d", &id, &sc) == 2) {
            if (id >= 0 && id < orbiter_career::kCareerContractCount) {
                g_contractClaimed[id] = (sc != 0);
            }
            continue;
        }
        if (std::sscanf(line, "m%d=%d,%c", &id, &sc, &rk) == 3) {
            if (id >= 0 && id < static_cast<int>(orbiter_mission::MissionId::Count)) {
                g_bestScore[id] = std::clamp(sc, 0, 1000);
                g_bestRank[id] = rk;
            }
        }
    }
    std::fclose(fp);
}

void SaveProgress() {
    FILE *fp = std::fopen("orbiter_mobile_progress.txt", "w");
    if (!fp) return;
    std::fprintf(fp, "streak=%d\n", g_pilotStreak);
    std::fprintf(fp, "xp=%d\n", g_pilotXp);
    std::fprintf(fp, "credits=%d\n", g_pilotCredits);
    for (int c = 0; c < orbiter_career::kCareerContractCount; ++c) {
        std::fprintf(fp, "c%d=%d\n", c, g_contractClaimed[c] ? 1 : 0);
    }
    for (int i = 1; i < static_cast<int>(orbiter_mission::MissionId::Count); ++i) {
        std::fprintf(fp, "m%d=%d,%c\n", i, g_bestScore[i], g_bestRank[i]);
    }
    std::fclose(fp);
}

ImU32 RankColor(char rank) {
    switch (rank) {
        case 'S': return IM_COL32(255, 210, 60, 255);
        case 'A': return IM_COL32(70, 215, 255, 255);
        case 'B': return IM_COL32(80, 225, 130, 255);
        case 'C': return IM_COL32(245, 190, 65, 255);
        default:  return IM_COL32(235, 95, 85, 255);
    }
}

void RenderMissionAndJuice(VESSEL *v, float w, float h) {
    using namespace orbiter_mission;
    LoadProgressOnce();

    OBJHANDLE hv = v->GetHandle();
    MissionTelemetry tel{};
    tel.simTime = oapiGetSimTime();
    tel.altitudeM = v->GetAltitude();
    double airspd = 0.0;
    if (oapiGetAirspeed(hv, &airspd)) tel.airspeedMs = airspd;

    VECTOR3 hvVec = {0.0, 0.0, 0.0};
    if (v->GetHorizonAirspeedVector(hvVec)) {
        tel.verticalSpeedMs = hvVec.y;
    }

    tel.mainThrottle = v->GetThrusterGroupLevel(THGROUP_MAIN);
    double fuelMass = oapiGetFuelMass(hv);
    double maxFuel = oapiGetMaxFuelMass(hv);
    tel.fuelPct = (maxFuel > 1e-3) ? std::clamp((fuelMass / maxFuel) * 100.0, 0.0, 100.0) : 100.0;

    VECTOR3 forceVec = {0.0, 0.0, 0.0};
    double mass = v->GetMass();
    if (mass > 1e-3 && v->GetForceVector(forceVec)) {
        double fMag = std::sqrt(forceVec.x * forceVec.x + forceVec.y * forceVec.y + forceVec.z * forceVec.z);
        tel.gForce = fMag / (mass * 9.80665);
    }
    tel.pitchDeg = v->GetPitch() * 57.29577951308232;
    tel.dynPressurePa = v->GetDynPressure();
    tel.groundContact = v->GroundContact();

    uint32_t dcnt = v->DockCount();
    for (uint32_t i = 0; i < dcnt; ++i) {
        if (v->DockingStatus(i) != 0) {
            tel.docked = true;
            break;
        }
    }

    VECTOR3 gpos = {0.0, 0.0, 0.0};
    v->GetGlobalPos(gpos);
    if (!g_hasStartPos && g_mission.status == MissionStatus::Active) {
        g_startGlobalPos = gpos;
        g_hasStartPos = true;
    }
    if (g_hasStartPos) {
        double dx = gpos.x - g_startGlobalPos.x;
        double dy = gpos.y - g_startGlobalPos.y;
        double dz = gpos.z - g_startGlobalPos.z;
        tel.horizontalDistM = std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    // Tactile haptic signatures for ignition & touchdown
    if (g_prevThrottle < 0.15 && tel.mainThrottle >= 0.65) {
        TriggerHaptic(180, 210);
    }
    if (!g_prevGround && tel.groundContact) {
        TriggerHaptic(140, 240);
    }
    g_prevThrottle = tel.mainThrottle;
    g_prevGround = tel.groundContact;

    // 1. AMOLED Plasma / Heat Glow Vignette (zero extra FBO cost)
    float heat = ComputeHeatGlowIntensity(tel.dynPressurePa, tel.airspeedMs);
    if (heat > 0.03f) {
        ImDrawList *bg = ImGui::GetBackgroundDrawList();
        float pulse = 0.85f + 0.15f * std::sin(static_cast<float>(tel.simTime) * 14.0f);
        int alpha = static_cast<int>(std::clamp(heat * pulse * 175.0f, 0.0f, 190.0f));
        float thick = (12.0f + 26.0f * heat) * g_layout.uiScale;
        ImU32 heatCol = IM_COL32(255, static_cast<int>(130 - 80 * heat), 24, alpha);
        bg->AddRect(ImVec2(0, 0), ImVec2(w, h), heatCol, 0.0f, 0, thick);
    }

    // 2. Step active Mission Director
    if (g_mission.status == MissionStatus::Active) {
        bool milestone = StepMission(g_mission, tel);
        if (milestone) {
            if (g_mission.status == MissionStatus::Completed) {
                TriggerHaptic(220, 255);
            } else if (g_mission.status == MissionStatus::Failed) {
                TriggerHaptic(300, 255);
            } else {
                TriggerHaptic(55, 160);
            }
        }
    }

    // Record score/rank/streak + Career XP/Credits/Contracts once on mission end
    if (!g_missionResultRecorded &&
        (g_mission.status == MissionStatus::Completed || g_mission.status == MissionStatus::Failed)) {
        g_missionResultRecorded = true;
        g_lastContractCleared = nullptr;
        int idx = static_cast<int>(g_mission.id);
        if (g_mission.status == MissionStatus::Completed && idx > 0 && idx < static_cast<int>(MissionId::Count)) {
            bool firstClear = (g_bestRank[idx] == '-');
            if (g_mission.result.score > g_bestScore[idx]) {
                g_bestScore[idx] = g_mission.result.score;
                g_bestRank[idx] = g_mission.result.rank;
            }
            if (g_mission.result.rank == 'S' || g_mission.result.rank == 'A' || g_mission.result.rank == 'B') {
                g_pilotStreak++;
            } else {
                g_pilotStreak = 0;
            }
            g_lastReward = orbiter_career::ComputeMissionReward(
                g_mission.result.rank, g_mission.result.score, g_pilotStreak, firstClear);
            g_pilotXp += g_lastReward.xpEarned;
            g_pilotCredits += g_lastReward.creditsEarned;

            // Check Career Contracts for bonus XP/Credits
            for (int c = 0; c < orbiter_career::kCareerContractCount; ++c) {
                if (g_contractClaimed[c]) continue;
                const auto &ct = orbiter_career::GetCareerContract(c);
                if (ct.targetMission == g_mission.id &&
                    orbiter_career::IsContractUnlocked(c, g_pilotXp - g_lastReward.xpEarned) &&
                    orbiter_career::IsContractSatisfied(c, g_mission.result.rank)) {
                    g_contractClaimed[c] = true;
                    g_pilotXp += ct.bonusXp;
                    g_pilotCredits += ct.bonusCredits;
                    g_lastReward.xpEarned += ct.bonusXp;
                    g_lastReward.creditsEarned += ct.bonusCredits;
                    g_lastContractCleared = ct.title;
                }
            }
            SaveProgress();
        } else if (g_mission.status == MissionStatus::Failed) {
            g_pilotStreak = 0;
            g_lastReward = orbiter_career::ComputeMissionReward('-', 0, 0, false);
            g_pilotXp += g_lastReward.xpEarned;
            g_pilotCredits += g_lastReward.creditsEarned;
            SaveProgress();
        }
    }

    // 2b. Fase 2: Smart Autopilot Assist (Real-Physics Guidance & Safety Guards)
    orbiter_career::SmartAssistOutput assistOut{};
    if (g_smartAssistMode != orbiter_career::SmartAssistMode::Off && !oapiGetPause()) {
        orbiter_career::SmartAssistInput in{};
        in.altitudeM = tel.altitudeM;
        in.airspeedMs = tel.airspeedMs;
        in.verticalSpeedMs = tel.verticalSpeedMs;
        in.pitchDeg = tel.pitchDeg;
        in.dynPressurePa = tel.dynPressurePa;
        in.gForce = tel.gForce;
        in.groundContact = tel.groundContact;
        in.pilotManualStick = g_stickActive || (g_rollCmd != 0);

        assistOut = orbiter_career::ComputeSmartAssist(g_smartAssistMode, in);
        if (assistOut.wantHLevel && !v->GetNavmodeState(NAVMODE_HLEVEL)) {
            v->ActivateNavmode(NAVMODE_HLEVEL);
        }
        if (assistOut.wantPrograde && !v->GetNavmodeState(NAVMODE_PROGRADE)) {
            v->ActivateNavmode(NAVMODE_PROGRADE);
        }
        if (assistOut.wantKillrot && !v->GetNavmodeState(NAVMODE_KILLROT)) {
            v->ActivateNavmode(NAVMODE_KILLROT);
        }
        if (assistOut.applyPitch) {
            int attMode = oapiGetAttitudeMode(hv);
            if (attMode == 0) {
                v->SetControlSurfaceLevel(AIRCTRL_ELEVATOR, static_cast<double>(assistOut.pitchCmd));
            } else {
                v->SetThrusterGroupLevel(THGROUP_ATT_PITCHUP,   assistOut.pitchCmd > 0.0f ? assistOut.pitchCmd : 0.0);
                v->SetThrusterGroupLevel(THGROUP_ATT_PITCHDOWN, assistOut.pitchCmd < 0.0f ? -assistOut.pitchCmd : 0.0);
            }
            g_smartAssistAppliedPitch = true;
        } else if (g_smartAssistAppliedPitch && !in.pilotManualStick) {
            v->SetThrusterGroupLevel(THGROUP_ATT_PITCHUP, 0.0);
            v->SetThrusterGroupLevel(THGROUP_ATT_PITCHDOWN, 0.0);
            v->SetControlSurfaceLevel(AIRCTRL_ELEVATOR, 0.0);
            g_smartAssistAppliedPitch = false;
        }
        if (assistOut.applyMainThrottle) {
            v->SetThrusterGroupLevel(THGROUP_MAIN, assistOut.mainThrottle);
        }
        if (assistOut.applyHoverThrottle) {
            v->SetThrusterGroupLevel(THGROUP_HOVER, assistOut.hoverThrottle);
        }
    } else if (g_smartAssistAppliedPitch && !g_stickActive) {
        v->SetThrusterGroupLevel(THGROUP_ATT_PITCHUP, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_PITCHDOWN, 0.0);
        v->SetControlSurfaceLevel(AIRCTRL_ELEVATOR, 0.0);
        g_smartAssistAppliedPitch = false;
    }

    // 3. Compact Telemetry Mini-Strip (ALT | SPD | V/S | FUEL | G) with subtle G/thrust micro-shake
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    const float s = g_layout.uiScale;
    float shake = ComputeShakeIntensity(tel.mainThrottle, tel.dynPressurePa, tel.gForce);
    float sx = (shake > 0.05f) ? std::sin(static_cast<float>(tel.simTime) * 53.0f) * shake * 3.5f * s : 0.0f;
    float sy = (shake > 0.05f) ? std::cos(static_cast<float>(tel.simTime) * 67.0f) * shake * 3.5f * s : 0.0f;

    char telBuf[128];
    if (tel.altitudeM >= 10000.0) {
        std::snprintf(telBuf, sizeof(telBuf), "ALT %.1f km  |  SPD %.0f m/s  |  V/S %+.0f  |  FUEL %.0f%%  |  %.1fG",
            tel.altitudeM * 0.001, tel.airspeedMs, tel.verticalSpeedMs, tel.fuelPct, tel.gForce);
    } else {
        std::snprintf(telBuf, sizeof(telBuf), "ALT %.0f m  |  SPD %.0f m/s  |  V/S %+.1f  |  FUEL %.0f%%  |  %.1fG",
            tel.altitudeM, tel.airspeedMs, tel.verticalSpeedMs, tel.fuelPct, tel.gForce);
    }
    ImVec2 tsz = ImGui::CalcTextSize(telBuf);
    float stripW = tsz.x + 24.0f * s;
    float stripH = tsz.y + 10.0f * s;
    float stripX = (w - stripW) * 0.5f + sx;
    float stripY = g_layout.topBtns[0].y + g_layout.topBtns[0].h + 8.0f * s + sy;
    dl->AddRectFilled(ImVec2(stripX, stripY), ImVec2(stripX + stripW, stripY + stripH), IM_COL32(10, 16, 26, 175), 6.0f * s);
    dl->AddRect(ImVec2(stripX, stripY), ImVec2(stripX + stripW, stripY + stripH), IM_COL32(75, 130, 195, 130), 6.0f * s, 0, 1.0f);
    dl->AddText(ImVec2(stripX + 12.0f * s, stripY + 5.0f * s), IM_COL32(225, 240, 255, 240), telBuf);

    // 3b. Compact Smart Autopilot Assist Live Guidance Banner (centered right under Telemetry Strip)
    if (assistOut.active) {
        char autoBuf[128];
        if (g_smartAssistMode == orbiter_career::SmartAssistMode::SmartAscent) {
            std::snprintf(autoBuf, sizeof(autoBuf), "SMART ASCENT  |  Pitch %.0f -> %.0f deg  |  %s",
                tel.pitchDeg, assistOut.targetPitchDeg, assistOut.maxQGuardActive ? "MAX-Q GUARD" : "FULL THRUST");
        } else if (g_smartAssistMode == orbiter_career::SmartAssistMode::SoftLanding) {
            std::snprintf(autoBuf, sizeof(autoBuf), "SOFT LANDING  |  V/S %+.1f -> %+.1f m/s  |  HOVER %.0f%%",
                tel.verticalSpeedMs, assistOut.targetVsMs, assistOut.hoverThrottle * 100.0);
        } else {
            std::snprintf(autoBuf, sizeof(autoBuf), "ORBIT HOLD  |  %s",
                assistOut.wantPrograde ? "PROGRADE STABILIZED" : "H-LEVEL + KILLROT");
        }
        ImVec2 asz = ImGui::CalcTextSize(autoBuf);
        float aw = asz.x + 20.0f * s;
        float ah = asz.y + 8.0f * s;
        float ax = (w - aw) * 0.5f;
        float ay = stripY + stripH + 5.0f * s;
        dl->AddRectFilled(ImVec2(ax, ay), ImVec2(ax + aw, ay + ah), IM_COL32(12, 46, 36, 200), 6.0f * s);
        dl->AddRect(ImVec2(ax, ay), ImVec2(ax + aw, ay + ah), IM_COL32(52, 211, 153, 210), 6.0f * s, 0, 1.2f);
        dl->AddText(ImVec2(ax + 10.0f * s, ay + 4.0f * s), IM_COL32(167, 243, 208, 255), autoBuf);
    }

    // 4. Minimalist Mission Director Objective Card (top-left below top bar)
    if (g_mission.status == MissionStatus::Active) {
        const MissionMeta &meta = GetMissionMeta(g_mission.id);
        float cardW = std::min(w * 0.34f, 360.0f * s);
        float cardH = 74.0f * s;
        float cardX = 12.0f * s + sx * 0.5f;
        float cardY = stripY + sy * 0.5f;

        dl->AddRectFilled(ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH), IM_COL32(10, 18, 30, 190), 8.0f * s);
        dl->AddRect(ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH), IM_COL32(56, 189, 248, 210), 8.0f * s, 0, 1.5f);

        char hdr[96];
        if (meta.timeLimitSec > 0.0f) {
            float rem = std::max(0.0f, meta.timeLimitSec - static_cast<float>(g_mission.elapsedSec));
            std::snprintf(hdr, sizeof(hdr), "%s  (%d/%d)  [%.0fs]", meta.title, g_mission.step + 1, g_mission.totalSteps, rem);
        } else {
            std::snprintf(hdr, sizeof(hdr), "%s  (%d/%d)", meta.title, g_mission.step + 1, g_mission.totalSteps);
        }
        dl->AddText(ImVec2(cardX + 10.0f * s, cardY + 6.0f * s), IM_COL32(125, 211, 252, 245), hdr);
        dl->AddText(ImVec2(cardX + 10.0f * s, cardY + 24.0f * s), IM_COL32(255, 255, 255, 255), g_mission.objectiveText);
        dl->AddText(ImVec2(cardX + 10.0f * s, cardY + 42.0f * s), IM_COL32(250, 204, 21, 225), g_mission.hintText);

        // Thin live progress bar at bottom of card
        float barX = cardX + 10.0f * s;
        float barY = cardY + cardH - 10.0f * s;
        float barW = cardW - 20.0f * s;
        float barH = 5.0f * s;
        dl->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barW, barY + barH), IM_COL32(30, 45, 65, 220), 2.5f * s);
        dl->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barW * std::clamp(g_mission.progress01, 0.0f, 1.0f), barY + barH),
            IM_COL32(34, 197, 94, 240), 2.5f * s);
    }

    // 5. Rank S-D Debriefing Modal (1-Tap Retry / Next / Free Flight)
    if (!g_debriefDismissed &&
        (g_mission.status == MissionStatus::Completed || g_mission.status == MissionStatus::Failed)) {
        const MissionMeta &meta = GetMissionMeta(g_mission.id);
        ImVec2 modSize(std::min(w * 0.78f, 620.0f * s), std::min(h * 0.76f, 340.0f * s));
        ImGui::SetNextWindowSize(modSize, ImGuiCond_Always);
        ImGui::SetNextWindowPos(ImVec2(w * 0.5f, h * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.08f, 0.14f, 0.95f));
        ImGui::Begin("Mission Debriefing", nullptr,
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar);

        if (g_mission.status == MissionStatus::Completed) {
            const auto &res = g_mission.result;
            ImGui::TextColored(ImVec4(0.30f, 0.90f, 0.55f, 1.0f), "MISI SELESAI: %s   |   STREAK: %dx", meta.title, g_pilotStreak);
            ImGui::Separator();
            if (ImGui::BeginTable("DebriefTbl", 2, ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextColumn();
                ImGui::SetWindowFontScale(2.8f);
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(RankColor(res.rank)), "RANK %c", res.rank);
                ImGui::SetWindowFontScale(1.0f);
                ImGui::Text("Skor: %d / 1000  (%d/3 Bintang)", res.score, res.stars);
                ImGui::Spacing();
                ImGui::TextUnformatted("Badge:");
                if (res.badgeMask == 0) ImGui::TextDisabled(" - (Kejar Rank S untuk badge!)");
                if (res.badgeMask & kBadgeFeatherTouch) ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), " * FEATHER TOUCH (<1 m/s)");
                if (res.badgeMask & kBadgeDeltaVMiser)  ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.6f, 1.0f), " * DELTA-V MISER (>=35%% fuel)");
                if (res.badgeMask & kBadgeVelvetAscent) ImGui::TextColored(ImVec4(0.9f, 0.8f, 1.0f, 1.0f), " * VELVET ASCENT (<=3G)");
                if (res.badgeMask & kBadgeFumesPrayers) ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), " * FUMES & PRAYERS (<5%% fuel)");
                if (res.badgeMask & kBadgeSpeedDemon)   ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.3f, 1.0f), " * SPEED DEMON");

                ImGui::TableNextColumn();
                ImGui::Text("Waktu     : %.1f dtk (Par %.0f)", res.elapsedSec, meta.parTimeSec);
                ImGui::Text("Sisa Fuel : %.1f%%", res.fuelLeftPct);
                ImGui::Text("Puncak G  : %.1f G", res.maxG);
                if (res.touchdownVsMs > 0.01f) {
                    ImGui::Text("Touchdown : %.2f m/s", res.touchdownVsMs);
                }
                int idx = static_cast<int>(g_mission.id);
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Rekor Terbaik: Rank %c (%d)", g_bestRank[idx], g_bestScore[idx]);
                ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.65f, 1.0f),
                    "Hadiah: +%d XP  |  +%d CR  [%s]",
                    g_lastReward.xpEarned, g_lastReward.creditsEarned,
                    orbiter_career::GetLicenseTitle(orbiter_career::GetLicenseTier(g_pilotXp)));
                if (g_lastContractCleared) {
                    ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.25f, 1.0f), "KONTRAK SELESAI: %s!", g_lastContractCleared);
                }
                ImGui::EndTable();
            }
        } else {
            ImGui::TextColored(ImVec4(0.95f, 0.32f, 0.28f, 1.0f), "MISI GAGAL: %s", meta.title);
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextWrapped("%s", g_mission.failReason);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        float btnW = (ImGui::GetContentRegionAvail().x - 16.0f) / 3.0f;
        float btnH = 44.0f * s;
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.82f, 1.0f));
        if (ImGui::Button("RETRY (1-TAP)", ImVec2(btnW, btnH))) {
            int curId = static_cast<int>(g_mission.id);
            StartMission(curId);
            if (g_pOrbiter) g_pOrbiter->Launch(meta.scenarioPath);
        }
        ImGui::PopStyleColor();
        ImGui::SameLine();
        int nextId = (static_cast<int>(g_mission.id) % (static_cast<int>(MissionId::Count) - 1)) + 1;
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.60f, 0.36f, 1.0f));
        if (ImGui::Button("MISI BERIKUTNYA", ImVec2(btnW, btnH))) {
            StartMission(nextId);
            if (g_pOrbiter) g_pOrbiter->Launch(GetMissionMeta(static_cast<MissionId>(nextId)).scenarioPath);
        }
        ImGui::PopStyleColor();
        ImGui::SameLine();
        if (ImGui::Button("TERBANG BEBAS", ImVec2(btnW, btnH))) {
            g_debriefDismissed = true;
            g_mission.status = MissionStatus::Inactive;
        }
        ImGui::End();
        ImGui::PopStyleColor();
    }
}

void NotifyAudioBackground(bool paused) {
    using BgFn = void (*)(bool);
    static BgFn fn = reinterpret_cast<BgFn>(dlsym(RTLD_DEFAULT, "orbiter_xrsound_set_background_paused"));
    if (!fn) {
        fn = reinterpret_cast<BgFn>(dlsym(RTLD_DEFAULT, "orbiter_xrsound_set_background_paused"));
    }
    if (fn) {
        fn(paused);
    }
}

void GetScreenSize(GUIManager *gui, float &w, float &h) {
    int iw = 0, ih = 0;
    if (gui && gui->hRenderWnd) {
        SDL_GetWindowSize(reinterpret_cast<SDL_Window *>(gui->hRenderWnd), &iw, &ih);
    }
    if (iw <= 0 || ih <= 0) {
        iw = g_pOrbiter ? static_cast<int>(g_pOrbiter->ViewW()) : 1920;
        ih = g_pOrbiter ? static_cast<int>(g_pOrbiter->ViewH()) : 1080;
    }
    w = static_cast<float>(iw > 0 ? iw : 1920);
    h = static_cast<float>(ih > 0 ? ih : 1080);
}

void ComputeLayout(float w, float h) {
    g_layout.screenW = w;
    g_layout.screenH = h;
    // On 2400x1080 (6.43" 409 PPI), h/540 = 2.0 -> buttons ~92-116px (~5.8-7.2mm), stick ~340px (~21mm)
    const float s = std::clamp(h / 540.0f, 1.0f, 2.35f);
    g_layout.uiScale = s;

    // Safe area margins clearing punch-hole cutout, AMOLED rounded corners & Android 13 edge gestures
    const float safeL = 42.0f * s;
    const float safeR = 42.0f * s;
    const float safeT = 14.0f * s;
    const float safeB = 22.0f * s;
    const float gap = 6.0f * s;

    // Top-right persistent toggle pills: [AUTO:...] [SYS] [HIDE/CTRL]
    const float pillH = 44.0f * s;
    const float toggleW = 64.0f * s;
    const float sysW = 58.0f * s;
    const float autoW = 92.0f * s;
    g_layout.btnToggle = {w - safeR - toggleW, safeT, toggleW, pillH};
    g_layout.btnSys    = {g_layout.btnToggle.x - gap - sysW, safeT, sysW, pillH};
    g_layout.btnAuto   = {g_layout.btnSys.x - gap - autoW, safeT, autoW, pillH};

    // Top Flight Bar (12 compact aerospace buttons centered in remaining top width)
    const float topAvailW = (g_layout.btnAuto.x - gap) - safeL;
    const float btnH = 44.0f * s;
    const float weights[HudLayout::TOP_BTN_COUNT] = {
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f, // KILL, PRO, RET, NML, HLVL
        1.35f,                         // RCS:ROT / LIN / AERO
        0.95f, 0.95f,                  // CAM, HUD
        0.80f, 1.05f, 0.80f,           // T-, 1x, T+
        1.15f                          // PAUSE/PLAY
    };
    float totalWeight = 0.0f;
    for (float wt : weights) totalWeight += wt;
    const float totalGaps = gap * (HudLayout::TOP_BTN_COUNT - 1);
    const float unitW = std::min(58.0f * s, std::max(32.0f * s, (topAvailW - totalGaps) / totalWeight));
    float barW = unitW * totalWeight + totalGaps;
    float curX = safeL + std::max(0.0f, (topAvailW - barW) * 0.5f);
    for (int i = 0; i < HudLayout::TOP_BTN_COUNT; ++i) {
        float bw = unitW * weights[i];
        g_layout.topBtns[i] = {curX, safeT, bw, btnH};
        curX += bw + gap;
    }

    // Left Panel: Vertical Throttle (Main / Hover / Retro)
    const float thrW = 62.0f * s;
    const float thrBtnH = 40.0f * s;
    const float thrSliderH = std::clamp(h * 0.34f, 140.0f * s, 210.0f * s);
    const float thrPad = 8.0f * s;
    const float thrTotalH = thrPad * 2.0f + thrBtnH * 3.0f + thrSliderH + gap * 3.0f;
    const float thrX = safeL;
    const float thrY = h - safeB - thrTotalH;
    g_layout.thrPanel   = {thrX, thrY, thrW + thrPad * 2.0f, thrTotalH};
    g_layout.thrModeBtn = {thrX + thrPad, thrY + thrPad, thrW, thrBtnH};
    g_layout.thrSlider  = {thrX + thrPad, g_layout.thrModeBtn.y + thrBtnH + gap, thrW, thrSliderH};
    g_layout.thrMaxBtn  = {thrX + thrPad, g_layout.thrSlider.y + thrSliderH + gap, thrW, thrBtnH};
    g_layout.thrCutBtn  = {thrX + thrPad, g_layout.thrMaxBtn.y + thrBtnH + gap, thrW, thrBtnH};

    // Right Panel: Virtual 6-DOF Attitude / Translation Stick + Roll/Fwd-Back + FINE 10%
    const float padSize = std::clamp(h * 0.31f, 150.0f * s, 185.0f * s);
    const float rBtnH = 42.0f * s;
    const float rPad = 8.0f * s;
    const float panelW = padSize + rPad * 2.0f;
    const float panelH = padSize + rBtnH + gap + rPad * 2.0f;
    const float rX = w - safeR - panelW;
    const float rY = h - safeB - panelH;
    g_layout.stickPanel = {rX, rY, panelW, panelH};

    const float subBtnW = (padSize - gap * 2.0f) / 3.0f;
    g_layout.rollLeftBtn  = {rX + rPad, rY + rPad, subBtnW, rBtnH};
    g_layout.fineBtn      = {rX + rPad + subBtnW + gap, rY + rPad, subBtnW, rBtnH};
    g_layout.rollRightBtn = {rX + rPad + (subBtnW + gap) * 2.0f, rY + rPad, subBtnW, rBtnH};
    g_layout.stickPad     = {rX + rPad, rY + rPad + rBtnH + gap, padSize, padSize};

    // SYS Drawer (DeltaGlider & cockpit systems: 2x4 grid below top-right pills)
    const float sysCellW = 74.0f * s;
    const float sysCellH = 44.0f * s;
    const float sysWTotal = sysCellW * 2.0f + gap + rPad * 2.0f;
    const float sysHTotal = sysCellH * 4.0f + gap * 3.0f + rPad * 2.0f;
    const float sx = w - safeR - sysWTotal;
    const float sy = safeT + pillH + gap;
    g_layout.sysPanel = {sx, sy, sysWTotal, sysHTotal};
    for (int i = 0; i < HudLayout::SYS_BTN_COUNT; ++i) {
        int col = i % 2;
        int row = i / 2;
        g_layout.sysBtns[i] = {
            sx + rPad + col * (sysCellW + gap),
            sy + rPad + row * (sysCellH + gap),
            sysCellW,
            sysCellH
        };
    }
}

int FindFinger(SDL_FingerID id) {
    for (int i = 0; i < MAX_FINGERS; ++i) {
        if (g_fingers[i].active && g_fingers[i].id == id) return i;
    }
    return -1;
}

int AllocFinger(SDL_FingerID id) {
    for (int i = 0; i < MAX_FINGERS; ++i) {
        if (!g_fingers[i].active) {
            g_fingers[i] = FingerTrack{};
            g_fingers[i].active = true;
            g_fingers[i].id = id;
            return i;
        }
    }
    return -1;
}

bool HasActiveRole(FingerRole role) {
    for (int i = 0; i < MAX_FINGERS; ++i) {
        if (g_fingers[i].active && g_fingers[i].role == role) return true;
    }
    return false;
}

int CountWorldFingers(int &idxA, int &idxB) {
    int count = 0;
    idxA = -1;
    idxB = -1;
    for (int i = 0; i < MAX_FINGERS; ++i) {
        if (g_fingers[i].active && g_fingers[i].role == FingerRole::World) {
            if (count == 0) idxA = i;
            else if (count == 1) idxB = i;
            ++count;
        }
    }
    return count;
}

void SendKeyTap(unsigned int oapiKey) {
    if (!g_pOrbiter) return;
    g_pOrbiter->KeyCallback(oapiKey, static_cast<char>(0x80));
    g_pOrbiter->KeyCallback(oapiKey, 0x00);
}

void StepTimeWarp(bool faster) {
    double cur = std::max(oapiGetTimeAcceleration(), 1e-6);
    static constexpr double kWarps[] = {0.1, 1.0, 10.0, 100.0, 1000.0, 10000.0};
    constexpr int kCount = static_cast<int>(sizeof(kWarps) / sizeof(kWarps[0]));
    int best = 1;
    double bestDiff = 1e18;
    double logCur = std::log10(cur);
    for (int i = 0; i < kCount; ++i) {
        double d = std::fabs(logCur - std::log10(kWarps[i]));
        if (d < bestDiff) {
            bestDiff = d;
            best = i;
        }
    }
    int next = faster ? std::min(best + 1, kCount - 1) : std::max(best - 1, 0);
    oapiSetTimeAcceleration(kWarps[next]);
}

void ZeroRcsForMode(VESSEL *v, int attMode) {
    if (!v) return;
    if (attMode == 0) {
        v->SetControlSurfaceLevel(AIRCTRL_ELEVATOR, 0.0);
        v->SetControlSurfaceLevel(AIRCTRL_AILERON, 0.0);
        v->SetControlSurfaceLevel(AIRCTRL_RUDDER, 0.0);
    } else if (attMode == 1) {
        v->SetThrusterGroupLevel(THGROUP_ATT_PITCHUP, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_PITCHDOWN, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_YAWRIGHT, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_YAWLEFT, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_BANKRIGHT, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_BANKLEFT, 0.0);
    } else if (attMode == 2) {
        v->SetThrusterGroupLevel(THGROUP_ATT_UP, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_DOWN, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_RIGHT, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_LEFT, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_FORWARD, 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_BACK, 0.0);
    }
}

void CycleAttitudeMode(VESSEL *v) {
    if (!v) return;
    OBJHANDLE h = v->GetHandle();
    int mode = oapiGetAttitudeMode(h);
    ZeroRcsForMode(v, mode);
    int next = (mode + 1) % 3; // 0=OFF(AERO) -> 1=ROT -> 2=LIN -> 0=OFF
    oapiSetAttitudeMode(h, next);
}

float ShapeResponse(float raw, float deadzone) {
    float mag = std::fabs(raw);
    if (mag <= deadzone) return 0.0f;
    float norm = std::clamp((mag - deadzone) / (1.0f - deadzone), 0.0f, 1.0f);
    // Exponential curve (pow 2.2) gives fine precision near center for docking
    float curved = std::pow(norm, 2.2f);
    return (raw < 0.0f) ? -curved : curved;
}

float ApplyGamepadDeadzone(Sint16 raw, float dz = 0.14f) {
    return ShapeResponse(static_cast<float>(raw) / 32767.0f, dz);
}

void ApplyAttitudeAxes(VESSEL *v, float pitchCmd, float yawCmd, float rollCmd) {
    if (!v) return;
    const float scale = g_fineRcs ? 0.10f : 1.0f;
    pitchCmd *= scale;
    yawCmd   *= scale;
    rollCmd  *= scale;

    int attMode = oapiGetAttitudeMode(v->GetHandle());
    if (attMode == 0) {
        // RCS:OFF -> Drive atmospheric aerodynamic control surfaces (DeltaGlider/Shuttle reentry & runway landing)
        v->SetControlSurfaceLevel(AIRCTRL_ELEVATOR, static_cast<double>(pitchCmd));
        v->SetControlSurfaceLevel(AIRCTRL_AILERON,  static_cast<double>(yawCmd));
        v->SetControlSurfaceLevel(AIRCTRL_RUDDER,   static_cast<double>(rollCmd));
        return;
    }

    if (attMode == 1) {
        // Rotational RCS
        v->SetThrusterGroupLevel(THGROUP_ATT_PITCHUP,   pitchCmd > 0.0f ? pitchCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_PITCHDOWN, pitchCmd < 0.0f ? -pitchCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_YAWRIGHT,  yawCmd > 0.0f ? yawCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_YAWLEFT,   yawCmd < 0.0f ? -yawCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_BANKRIGHT, rollCmd > 0.0f ? rollCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_BANKLEFT,  rollCmd < 0.0f ? -rollCmd : 0.0);
    } else if (attMode == 2) {
        // Linear translation RCS
        v->SetThrusterGroupLevel(THGROUP_ATT_UP,      pitchCmd > 0.0f ? pitchCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_DOWN,    pitchCmd < 0.0f ? -pitchCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_RIGHT,   yawCmd > 0.0f ? yawCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_LEFT,    yawCmd < 0.0f ? -yawCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_FORWARD, rollCmd > 0.0f ? rollCmd : 0.0);
        v->SetThrusterGroupLevel(THGROUP_ATT_BACK,    rollCmd < 0.0f ? -rollCmd : 0.0);
    }
}

THGROUP_TYPE ActiveThrottleGroup() {
    static constexpr THGROUP_TYPE kGroups[3] = {THGROUP_MAIN, THGROUP_HOVER, THGROUP_RETRO};
    return kGroups[g_throttleMode % 3];
}

void UpdateThrottleFromY(VESSEL *v, float py) {
    if (!v) return;
    float t = 1.0f - (py - g_layout.thrSlider.y) / std::max(g_layout.thrSlider.h, 1.0f);
    t = std::clamp(t, 0.0f, 1.0f);
    v->SetThrusterGroupLevel(ActiveThrottleGroup(), static_cast<double>(t));
}

void UpdateStickFromPos(float px, float py) {
    ImVec2 c = g_layout.stickPad.Center();
    float r = g_layout.stickPad.w * 0.45f;
    float dx = (px - c.x) / std::max(r, 1.0f);
    float dy = (py - c.y) / std::max(r, 1.0f);
    float len = std::sqrt(dx * dx + dy * dy);
    if (len > 1.0f) {
        dx /= len;
        dy /= len;
    }
    g_stickX = dx;
    g_stickY = dy;
}

bool HandleHudTap(VESSEL *v, float px, float py) {
    // 1. Always-available toggle pills
    if (g_layout.btnToggle.Contains(px, py)) {
        g_overlayVisible = !g_overlayVisible;
        if (!g_overlayVisible) g_sysDrawerOpen = false;
        return true;
    }
    if (g_layout.btnSys.Contains(px, py)) {
        g_sysDrawerOpen = !g_sysDrawerOpen;
        return true;
    }
    if (g_layout.btnAuto.Contains(px, py)) {
        int nextMode = (static_cast<int>(g_smartAssistMode) + 1) %
                       static_cast<int>(orbiter_career::SmartAssistMode::Count);
        g_smartAssistMode = static_cast<orbiter_career::SmartAssistMode>(nextMode);
        TriggerHaptic(35, 140);
        return true;
    }

    // 2. SYS Drawer buttons (when open)
    if (g_sysDrawerOpen && g_layout.sysPanel.Contains(px, py)) {
        if (g_layout.sysBtns[0].Contains(px, py)) {
            SendKeyTap(OAPI_KEY_G); // Landing Gear
        } else if (g_layout.sysBtns[1].Contains(px, py)) {
            SendKeyTap(OAPI_KEY_B); // Airbrake
        } else if (g_layout.sysBtns[2].Contains(px, py)) {
            g_wheelBrake = !g_wheelBrake;
            if (v) v->SetWheelbrakeLevel(g_wheelBrake ? 1.0 : 0.0, 0, true);
        } else if (g_layout.sysBtns[3].Contains(px, py)) {
            SendKeyTap(OAPI_KEY_F8); // Cockpit Mode (Glass/2D/VC)
        } else if (g_layout.sysBtns[4].Contains(px, py)) {
            if (v) {
                double trim = std::clamp(v->GetControlSurfaceLevel(AIRCTRL_ELEVATORTRIM) + 0.1, -1.0, 1.0);
                v->SetControlSurfaceLevel(AIRCTRL_ELEVATORTRIM, trim);
            }
        } else if (g_layout.sysBtns[5].Contains(px, py)) {
            if (v) {
                double trim = std::clamp(v->GetControlSurfaceLevel(AIRCTRL_ELEVATORTRIM) - 0.1, -1.0, 1.0);
                v->SetControlSurfaceLevel(AIRCTRL_ELEVATORTRIM, trim);
            }
        } else if (g_layout.sysBtns[6].Contains(px, py)) {
            if (v && v->DockCount() > 0) {
                for (uint32_t dp = 0; dp < v->DockCount(); ++dp) {
                    if (v->DockingStatus(dp) == 1) { v->Undock(dp); break; }
                }
            }
        } else if (g_layout.sysBtns[7].Contains(px, py)) {
            SendKeyTap(OAPI_KEY_F4); // Orbiter Menu Dialog
        }
        return true;
    }

    if (!g_overlayVisible) return false;

    // 3. Top Flight Bar
    static constexpr int kNavModes[5] = {
        NAVMODE_KILLROT, NAVMODE_PROGRADE, NAVMODE_RETROGRADE, NAVMODE_NORMAL, NAVMODE_HLEVEL
    };
    for (int i = 0; i < 5; ++i) {
        if (g_layout.topBtns[i].Contains(px, py)) {
            if (v) v->ToggleNavmode(kNavModes[i]);
            return true;
        }
    }
    if (g_layout.topBtns[5].Contains(px, py)) {
        CycleAttitudeMode(v);
        return true;
    }
    if (g_layout.topBtns[6].Contains(px, py)) {
        SendKeyTap(OAPI_KEY_F1); // Camera view
        return true;
    }
    if (g_layout.topBtns[7].Contains(px, py)) {
        SendKeyTap(OAPI_KEY_H); // HUD mode
        return true;
    }
    if (g_layout.topBtns[8].Contains(px, py)) {
        StepTimeWarp(false);
        return true;
    }
    if (g_layout.topBtns[9].Contains(px, py)) {
        oapiSetTimeAcceleration(1.0);
        return true;
    }
    if (g_layout.topBtns[10].Contains(px, py)) {
        StepTimeWarp(true);
        return true;
    }
    if (g_layout.topBtns[11].Contains(px, py)) {
        oapiSetPause(!oapiGetPause());
        return true;
    }

    // 4. Throttle cluster buttons
    if (g_layout.thrModeBtn.Contains(px, py)) {
        g_throttleMode = (g_throttleMode + 1) % 3;
        return true;
    }
    if (g_layout.thrMaxBtn.Contains(px, py)) {
        if (v) v->SetThrusterGroupLevel(ActiveThrottleGroup(), 1.0);
        return true;
    }
    if (g_layout.thrCutBtn.Contains(px, py)) {
        if (v) {
            v->SetThrusterGroupLevel(THGROUP_MAIN, 0.0);
            v->SetThrusterGroupLevel(THGROUP_HOVER, 0.0);
            v->SetThrusterGroupLevel(THGROUP_RETRO, 0.0);
        }
        return true;
    }

    // 5. FINE 10% RCS toggle
    if (g_layout.fineBtn.Contains(px, py)) {
        g_fineRcs = !g_fineRcs;
        return true;
    }

    return false;
}

void OpenFirstController() {
    if (g_controller) return;
    int num = SDL_NumJoysticks();
    for (int i = 0; i < num; ++i) {
        if (SDL_IsGameController(i)) {
            g_controller = SDL_GameControllerOpen(i);
            if (g_controller) {
                __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                    "Opened GameController: %s", SDL_GameControllerName(g_controller));
                break;
            }
        }
    }
}

void UpdateGamepad() {
    if (!g_controller) return;
    VESSEL *v = oapiGetFocusInterface();
    if (!v) return;

    float lx = ApplyGamepadDeadzone(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_LEFTX));
    float ly = ApplyGamepadDeadzone(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_LEFTY));
    float rx = ApplyGamepadDeadzone(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_RIGHTX));
    float r2 = static_cast<float>(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) / 32767.0f;
    float l2 = static_cast<float>(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT)) / 32767.0f;

    // Edge-triggered attitude update: NEVER overwrite active autopilot navmodes when stick is neutral
    if (!g_stickActive && g_rollCmd == 0) {
        bool anyAxis = (std::fabs(lx) > 0.001f || std::fabs(ly) > 0.001f || std::fabs(rx) > 0.001f);
        if (anyAxis) {
            ApplyAttitudeAxes(v, -ly, lx, rx);
            g_gamepadAttActive = true;
        } else if (g_gamepadAttActive) {
            ApplyAttitudeAxes(v, 0.0f, 0.0f, 0.0f);
            g_gamepadAttActive = false;
        }
    }

    // Mutually exclusive, edge-triggered Main/Retro triggers
    if (r2 > 0.05f) {
        if (g_l2Active) {
            v->SetThrusterGroupLevel(THGROUP_RETRO, 0.0);
            g_l2Active = false;
        }
        v->SetThrusterGroupLevel(THGROUP_MAIN, std::clamp(static_cast<double>(r2), 0.0, 1.0));
        g_r2Active = true;
    } else if (g_r2Active) {
        v->SetThrusterGroupLevel(THGROUP_MAIN, 0.0);
        g_r2Active = false;
    }

    if (l2 > 0.05f && !g_r2Active) {
        v->SetThrusterGroupLevel(THGROUP_RETRO, std::clamp(static_cast<double>(l2), 0.0, 1.0));
        g_l2Active = true;
    } else if (g_l2Active) {
        v->SetThrusterGroupLevel(THGROUP_RETRO, 0.0);
        g_l2Active = false;
    }
}

void DrawHudButton(ImDrawList *dl, const Rect &r, const char *label, ImU32 bgCol, ImU32 borderCol, ImU32 textCol = IM_COL32(235, 244, 255, 255)) {
    const float rounding = 7.0f * g_layout.uiScale;
    dl->AddRectFilled(r.Min(), r.Max(), bgCol, rounding);
    dl->AddRect(r.Min(), r.Max(), borderCol, rounding, 0, 1.5f);
    ImVec2 ts = ImGui::CalcTextSize(label);
    ImVec2 tp(r.x + (r.w - ts.x) * 0.5f, r.y + (r.h - ts.y) * 0.5f);
    dl->AddText(tp, textCol, label);
}

} // namespace

void PollEvents(GUIManager *gui, bool splashScreen) {
    (void)splashScreen;
    if (!g_gamepadSubsysInit) {
        if (SDL_WasInit(SDL_INIT_GAMECONTROLLER) == 0) {
            SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK);
        }
        OpenFirstController();
        g_gamepadSubsysInit = true;
    }

    float screenW = 1920.0f, screenH = 1080.0f;
    GetScreenSize(gui, screenW, screenH);
    ComputeLayout(screenW, screenH);

    ImGuiIO &io = ImGui::GetIO();
    VESSEL *focusVessel = oapiGetFocusInterface();
    const bool inFlight = (focusVessel != nullptr);

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
            case SDL_APP_TERMINATING:
                g_shouldClose = true;
                break;

            case SDL_APP_WILLENTERBACKGROUND:
                NotifyAudioBackground(true);
                if (inFlight && !oapiGetPause()) {
                    oapiSetPause(true);
                    g_bgAutoPaused = true;
                }
                break;

            case SDL_APP_DIDENTERFOREGROUND:
                NotifyAudioBackground(false);
                if (g_bgAutoPaused) {
                    oapiSetPause(false);
                    g_bgAutoPaused = false;
                }
                break;

            case SDL_WINDOWEVENT:
                if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                    ev.window.event == SDL_WINDOWEVENT_RESIZED) {
                    if (gui) {
                        gui->framebuffer_size_callback(gui->hRenderWnd, ev.window.data1, ev.window.data2);
                    }
                    GetScreenSize(gui, screenW, screenH);
                    ComputeLayout(screenW, screenH);
                }
                break;

            case SDL_CONTROLLERDEVICEADDED:
                OpenFirstController();
                break;

            case SDL_CONTROLLERDEVICEREMOVED:
                if (g_controller &&
                    SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_controller)) == ev.cdevice.which) {
                    SDL_GameControllerClose(g_controller);
                    g_controller = nullptr;
                    OpenFirstController();
                }
                break;

            case SDL_CONTROLLERBUTTONDOWN: {
                VESSEL *v = oapiGetFocusInterface();
                switch (ev.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_A:
                        if (v) v->ToggleNavmode(NAVMODE_KILLROT);
                        break;
                    case SDL_CONTROLLER_BUTTON_B:
                        CycleAttitudeMode(v);
                        break;
                    case SDL_CONTROLLER_BUTTON_X:
                        SendKeyTap(OAPI_KEY_F1);
                        break;
                    case SDL_CONTROLLER_BUTTON_Y:
                        SendKeyTap(OAPI_KEY_H);
                        break;
                    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
                        StepTimeWarp(false);
                        break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
                        StepTimeWarp(true);
                        break;
                    case SDL_CONTROLLER_BUTTON_BACK:
                        g_fineRcs = !g_fineRcs;
                        break;
                    case SDL_CONTROLLER_BUTTON_START:
                        oapiSetPause(!oapiGetPause());
                        break;
                    default:
                        break;
                }
                break;
            }

            case SDL_FINGERDOWN: {
                float px = ev.tfinger.x * screenW;
                float py = ev.tfinger.y * screenH;
                int slot = AllocFinger(ev.tfinger.fingerId);
                if (slot < 0) break;

                g_fingers[slot].startX = px;
                g_fingers[slot].startY = py;
                g_fingers[slot].x = px;
                g_fingers[slot].y = py;

                // 1. Native Dual-Thumb Flight HUD Hit-Test (ZERO ImGui single-mouse conflict!)
                if (inFlight) {
                    if (g_overlayVisible && g_layout.thrSlider.Contains(px, py) && !HasActiveRole(FingerRole::ThrottleSlider)) {
                        g_fingers[slot].role = FingerRole::ThrottleSlider;
                        UpdateThrottleFromY(focusVessel, py);
                        break;
                    }
                    if (g_overlayVisible && g_layout.stickPad.Contains(px, py) && !HasActiveRole(FingerRole::VirtualStick)) {
                        g_fingers[slot].role = FingerRole::VirtualStick;
                        g_stickActive = true;
                        UpdateStickFromPos(px, py);
                        break;
                    }
                    if (g_overlayVisible && g_layout.rollLeftBtn.Contains(px, py)) {
                        g_fingers[slot].role = FingerRole::RollLeft;
                        g_rollCmd = -1;
                        break;
                    }
                    if (g_overlayVisible && g_layout.rollRightBtn.Contains(px, py)) {
                        g_fingers[slot].role = FingerRole::RollRight;
                        g_rollCmd = +1;
                        break;
                    }
                    if (HandleHudTap(focusVessel, px, py)) {
                        g_fingers[slot].role = FingerRole::HudButton;
                        break;
                    }
                    if ((g_overlayVisible && (g_layout.thrPanel.Contains(px, py) || g_layout.stickPanel.Contains(px, py))) ||
                        (g_sysDrawerOpen && g_layout.sysPanel.Contains(px, py))) {
                        g_fingers[slot].role = FingerRole::HudButton;
                        break;
                    }
                }

                // 2. Non-HUD ImGui windows (Launchpad / Orbiter dialogs): 1 primary finger
                if (!inFlight || (io.WantCaptureMouse && !HasActiveRole(FingerRole::ImGui))) {
                    g_fingers[slot].role = FingerRole::ImGui;
                    io.AddMousePosEvent(px, py);
                    io.AddMouseButtonEvent(0, true);
                    break;
                }

                // 3. World 3D / MFD / Cockpit touch
                g_fingers[slot].role = FingerRole::World;
                glfwSetCursorPos(gui ? gui->hRenderWnd : nullptr, px, py);

                int a, b;
                if (CountWorldFingers(a, b) >= 2) {
                    float dx = g_fingers[a].x - g_fingers[b].x;
                    float dy = g_fingers[a].y - g_fingers[b].y;
                    g_lastPinchDist = std::sqrt(dx * dx + dy * dy);
                    g_pinchActive = true;
                    g_fingers[a].wasInPinch = true;
                    g_fingers[b].wasInPinch = true;
                    if (g_fingers[a].draggingCamera && g_pOrbiter) {
                        g_pOrbiter->MouseEvent(oapi::MOUSE_RBUTTONUP, oapi::MOUSE_NONE, g_fingers[a].x, g_fingers[a].y);
                        g_fingers[a].draggingCamera = false;
                    }
                }
                break;
            }

            case SDL_FINGERMOTION: {
                float px = ev.tfinger.x * screenW;
                float py = ev.tfinger.y * screenH;
                int slot = FindFinger(ev.tfinger.fingerId);
                if (slot < 0) break;
                g_fingers[slot].x = px;
                g_fingers[slot].y = py;

                switch (g_fingers[slot].role) {
                    case FingerRole::ThrottleSlider:
                        UpdateThrottleFromY(focusVessel, py);
                        break;
                    case FingerRole::VirtualStick:
                        UpdateStickFromPos(px, py);
                        break;
                    case FingerRole::ImGui:
                        io.AddMousePosEvent(px, py);
                        break;
                    case FingerRole::World: {
                        int a, b;
                        int worldCount = CountWorldFingers(a, b);
                        if (worldCount >= 2 && g_pinchActive) {
                            float dx = g_fingers[a].x - g_fingers[b].x;
                            float dy = g_fingers[a].y - g_fingers[b].y;
                            float dist = std::sqrt(dx * dx + dy * dy);
                            float delta = dist - g_lastPinchDist;
                            g_lastPinchDist = dist;
                            if (g_pOrbiter && std::fabs(delta) > 1.0f) {
                                g_pOrbiter->MouseEvent(oapi::MOUSE_WHEEL, oapi::MOUSE_NONE, 0.0, delta * 2.5);
                            }
                        } else if (worldCount == 1 && slot == a && g_pOrbiter && !g_fingers[slot].wasInPinch) {
                            float moveDist = std::hypot(px - g_fingers[slot].startX, py - g_fingers[slot].startY);
                            if (!g_fingers[slot].draggingCamera && moveDist >= 14.0f) {
                                g_fingers[slot].draggingCamera = true;
                                glfwSetCursorPos(gui ? gui->hRenderWnd : nullptr, g_fingers[slot].startX, g_fingers[slot].startY);
                                g_pOrbiter->MouseEvent(oapi::MOUSE_RBUTTONDOWN, oapi::MOUSE_NONE,
                                                       g_fingers[slot].startX, g_fingers[slot].startY);
                            }
                            if (g_fingers[slot].draggingCamera) {
                                glfwSetCursorPos(gui ? gui->hRenderWnd : nullptr, px, py);
                                g_pOrbiter->MouseEvent(oapi::MOUSE_MOVE, oapi::MOUSE_NONE, px, py);
                            }
                        }
                        break;
                    }
                    default:
                        break;
                }
                break;
            }

            case SDL_FINGERUP: {
                float px = ev.tfinger.x * screenW;
                float py = ev.tfinger.y * screenH;
                int slot = FindFinger(ev.tfinger.fingerId);
                if (slot < 0) break;

                switch (g_fingers[slot].role) {
                    case FingerRole::VirtualStick:
                        g_stickX = 0.0f;
                        g_stickY = 0.0f;
                        g_stickActive = false;
                        break;
                    case FingerRole::RollLeft:
                    case FingerRole::RollRight:
                        g_rollCmd = 0;
                        break;
                    case FingerRole::ImGui:
                        io.AddMousePosEvent(px, py);
                        io.AddMouseButtonEvent(0, false);
                        break;
                    case FingerRole::World:
                        if (g_pOrbiter) {
                            if (g_fingers[slot].draggingCamera) {
                                glfwSetCursorPos(gui ? gui->hRenderWnd : nullptr, px, py);
                                g_pOrbiter->MouseEvent(oapi::MOUSE_RBUTTONUP, oapi::MOUSE_NONE, px, py);
                            } else if (!g_fingers[slot].wasInPinch && !g_pinchActive) {
                                // Send MOUSE_MOVE first so MenuInfoBar & MFD highlight states update before click
                                glfwSetCursorPos(gui ? gui->hRenderWnd : nullptr, px, py);
                                g_pOrbiter->MouseEvent(oapi::MOUSE_MOVE, oapi::MOUSE_NONE, px, py);
                                g_pOrbiter->MouseEvent(oapi::MOUSE_LBUTTONDOWN, oapi::MOUSE_NONE, px, py);
                                g_pOrbiter->MouseEvent(oapi::MOUSE_LBUTTONUP, oapi::MOUSE_NONE, px, py);
                            }
                        }
                        break;
                    default:
                        break;
                }

                g_fingers[slot].active = false;
                g_fingers[slot].role = FingerRole::None;

                int a, b;
                if (CountWorldFingers(a, b) < 2) {
                    g_pinchActive = false;
                }
                break;
            }

            case SDL_KEYDOWN:
                if (ev.key.keysym.scancode == SDL_SCANCODE_AC_BACK) {
                    if (g_sysDrawerOpen) {
                        g_sysDrawerOpen = false;
                    } else {
                        oapiSetPause(!oapiGetPause());
                    }
                }
                break;

            default:
                break;
        }
    }

    // Apply native virtual stick / roll with exponential curve + edge-triggered release
    if (focusVessel) {
        if (g_stickActive || g_rollCmd != 0) {
            float pitch = ShapeResponse(-g_stickY, 0.06f);
            float yaw   = ShapeResponse(g_stickX, 0.06f);
            float roll  = static_cast<float>(g_rollCmd);
            ApplyAttitudeAxes(focusVessel, pitch, yaw, roll);
            g_wasStickOrRoll = true;
        } else if (g_wasStickOrRoll) {
            ApplyAttitudeAxes(focusVessel, 0.0f, 0.0f, 0.0f);
            g_wasStickOrRoll = false;
        }
    }

    UpdateGamepad();
}

void RenderOverlay(GUIManager *gui) {
    (void)gui;
    VESSEL *v = oapiGetFocusInterface();
    if (!v) return;

    ImGuiIO &io = ImGui::GetIO();
    const float w = io.DisplaySize.x;
    const float h = io.DisplaySize.y;
    if (w < 100.0f || h < 100.0f) return;

    ComputeLayout(w, h);
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    const float rounding = 9.0f * g_layout.uiScale;

    const ImU32 colPanelBg   = IM_COL32(12, 18, 28, 165);
    const ImU32 colPanelLine = IM_COL32(75, 130, 195, 140);
    const ImU32 colBtnIdle   = IM_COL32(28, 40, 58, 200);
    const ImU32 colBtnActive = IM_COL32(36, 152, 86, 230);
    const ImU32 colBtnWarn   = IM_COL32(195, 62, 48, 230);
    const ImU32 colBtnAmber  = IM_COL32(210, 140, 28, 230);
    const ImU32 colBtnCyan   = IM_COL32(34, 128, 196, 225);

    // 1. Always-visible Top-Right Pills: [AUTO:...] [SYS] [HIDE/CTRL]
    DrawHudButton(dl, g_layout.btnAuto, orbiter_career::GetSmartAssistShortLabel(g_smartAssistMode),
        (g_smartAssistMode != orbiter_career::SmartAssistMode::Off) ? colBtnActive : colBtnIdle, colPanelLine);
    DrawHudButton(dl, g_layout.btnSys, "SYS",
        g_sysDrawerOpen ? colBtnCyan : colBtnIdle, colPanelLine);
    DrawHudButton(dl, g_layout.btnToggle, g_overlayVisible ? "HIDE" : "CTRL",
        g_overlayVisible ? colBtnIdle : colBtnCyan, colPanelLine);

    // 2. SYS Drawer (DeltaGlider & Cockpit Controls)
    if (g_sysDrawerOpen) {
        dl->AddRectFilled(g_layout.sysPanel.Min(), g_layout.sysPanel.Max(), colPanelBg, rounding);
        dl->AddRect(g_layout.sysPanel.Min(), g_layout.sysPanel.Max(), colPanelLine, rounding, 0, 1.5f);
        const char *sysLabels[HudLayout::SYS_BTN_COUNT] = {
            "GEAR", "ABRK", g_wheelBrake ? "BRK:ON" : "BRK", "PNL",
            "TRIM+", "TRIM-", "UNDOCK", "MENU"
        };
        for (int i = 0; i < HudLayout::SYS_BTN_COUNT; ++i) {
            ImU32 bg = (i == 2 && g_wheelBrake) ? colBtnAmber : colBtnIdle;
            DrawHudButton(dl, g_layout.sysBtns[i], sysLabels[i], bg, colPanelLine);
        }
    }

    if (!g_overlayVisible) return;

    // 3. Top Flight Bar
    static constexpr int kNavModes[5] = {
        NAVMODE_KILLROT, NAVMODE_PROGRADE, NAVMODE_RETROGRADE, NAVMODE_NORMAL, NAVMODE_HLEVEL
    };
    const char *navLabels[5] = {"KILL", "PRO", "RET", "NML", "HLVL"};
    for (int i = 0; i < 5; ++i) {
        bool active = v->GetNavmodeState(kNavModes[i]);
        DrawHudButton(dl, g_layout.topBtns[i], navLabels[i], active ? colBtnActive : colBtnIdle, colPanelLine);
    }

    int attMode = oapiGetAttitudeMode(v->GetHandle());
    const char *rcsLabel = (attMode == 1) ? "RCS:ROT" : (attMode == 2 ? "RCS:LIN" : "AERO");
    DrawHudButton(dl, g_layout.topBtns[5], rcsLabel,
        (attMode == 2) ? colBtnCyan : ((attMode == 0) ? colBtnAmber : colBtnIdle), colPanelLine);
    DrawHudButton(dl, g_layout.topBtns[6], "CAM", colBtnIdle, colPanelLine);
    DrawHudButton(dl, g_layout.topBtns[7], "HUD", colBtnIdle, colPanelLine);
    DrawHudButton(dl, g_layout.topBtns[8], "T-",  colBtnIdle, colPanelLine);

    char warpBuf[24];
    double warp = oapiGetTimeAcceleration();
    if (warp < 1.0) std::snprintf(warpBuf, sizeof(warpBuf), "%.1fx", warp);
    else std::snprintf(warpBuf, sizeof(warpBuf), "%.0fx", warp);
    bool thrustUnderWarp = (warp >= 10.0) && (v->GetThrusterGroupLevel(THGROUP_MAIN) > 0.01);
    DrawHudButton(dl, g_layout.topBtns[9], warpBuf,
        thrustUnderWarp ? colBtnWarn : (warp > 1.01 ? colBtnAmber : colBtnIdle), colPanelLine);
    DrawHudButton(dl, g_layout.topBtns[10], "T+", colBtnIdle, colPanelLine);

    bool paused = oapiGetPause();
    DrawHudButton(dl, g_layout.topBtns[11], paused ? "PLAY" : "PAUSE",
        paused ? colBtnWarn : colBtnIdle, colPanelLine);

    // 4. Left Panel: Native Multi-Touch Vertical Throttle
    dl->AddRectFilled(g_layout.thrPanel.Min(), g_layout.thrPanel.Max(), colPanelBg, rounding);
    dl->AddRect(g_layout.thrPanel.Min(), g_layout.thrPanel.Max(), colPanelLine, rounding, 0, 1.5f);

    const char *modeNames[3] = {"MAIN", "HOVR", "RTR"};
    DrawHudButton(dl, g_layout.thrModeBtn, modeNames[g_throttleMode % 3], colBtnCyan, colPanelLine);

    float level = static_cast<float>(v->GetThrusterGroupLevel(ActiveThrottleGroup()));
    const Rect &sl = g_layout.thrSlider;
    dl->AddRectFilled(sl.Min(), sl.Max(), IM_COL32(18, 26, 38, 220), 6.0f * g_layout.uiScale);
    float fillH = sl.h * std::clamp(level, 0.0f, 1.0f);
    if (fillH > 1.0f) {
        ImU32 fillCol = (g_throttleMode == 2) ? IM_COL32(220, 110, 40, 225) : IM_COL32(52, 182, 245, 225);
        dl->AddRectFilled(ImVec2(sl.x, sl.y + sl.h - fillH), sl.Max(), fillCol, 6.0f * g_layout.uiScale);
    }
    dl->AddRect(sl.Min(), sl.Max(), colPanelLine, 6.0f * g_layout.uiScale, 0, 1.5f);
    char pctBuf[16];
    std::snprintf(pctBuf, sizeof(pctBuf), "%.0f%%", level * 100.0f);
    ImVec2 pctSz = ImGui::CalcTextSize(pctBuf);
    dl->AddText(ImVec2(sl.x + (sl.w - pctSz.x) * 0.5f, sl.y + (sl.h - pctSz.y) * 0.5f),
                IM_COL32(255, 255, 255, 245), pctBuf);

    DrawHudButton(dl, g_layout.thrMaxBtn, "MAX", colBtnIdle, colPanelLine);
    DrawHudButton(dl, g_layout.thrCutBtn, "CUT", colBtnWarn, colPanelLine);

    // 5. Right Panel: Native Multi-Touch Virtual Stick + Dynamic Roll/Fwd-Back + FINE 10%
    dl->AddRectFilled(g_layout.stickPanel.Min(), g_layout.stickPanel.Max(), colPanelBg, rounding);
    dl->AddRect(g_layout.stickPanel.Min(), g_layout.stickPanel.Max(), colPanelLine, rounding, 0, 1.5f);

    const char *leftLbl  = (attMode == 2) ? "BACK" : "ROLL L";
    const char *rightLbl = (attMode == 2) ? "FWD"  : "ROLL R";
    DrawHudButton(dl, g_layout.rollLeftBtn, leftLbl,
        (g_rollCmd < 0) ? colBtnCyan : colBtnIdle, colPanelLine);
    DrawHudButton(dl, g_layout.fineBtn, g_fineRcs ? "10%" : "100%",
        g_fineRcs ? colBtnActive : colBtnIdle, colPanelLine);
    DrawHudButton(dl, g_layout.rollRightBtn, rightLbl,
        (g_rollCmd > 0) ? colBtnCyan : colBtnIdle, colPanelLine);

    ImVec2 center = g_layout.stickPad.Center();
    float radius = g_layout.stickPad.w * 0.46f;
    dl->AddCircleFilled(center, radius, IM_COL32(18, 26, 40, 190), 48);
    dl->AddCircle(center, radius, g_fineRcs ? IM_COL32(72, 220, 130, 220) : IM_COL32(90, 175, 255, 200), 48, 2.5f);
    dl->AddCircle(center, radius * 0.45f, IM_COL32(255, 255, 255, 38), 32, 1.0f);
    dl->AddLine(ImVec2(center.x - radius * 0.72f, center.y), ImVec2(center.x + radius * 0.72f, center.y), IM_COL32(255, 255, 255, 55), 1.2f);
    dl->AddLine(ImVec2(center.x, center.y - radius * 0.72f), ImVec2(center.x, center.y + radius * 0.72f), IM_COL32(255, 255, 255, 55), 1.2f);

    ImVec2 nub(center.x + g_stickX * radius * 0.75f, center.y + g_stickY * radius * 0.75f);
    dl->AddCircleFilled(nub, radius * 0.24f,
        g_stickActive ? IM_COL32(80, 210, 255, 245) : IM_COL32(165, 192, 224, 195), 28);

    // 6. MVP Fase 1: Mission Director, Telemetry Mini-Strip, Plasma Heat Vignette & Rank S Debriefing
    RenderMissionAndJuice(v, w, h);
}

void StartMission(int missionId) {
    using namespace orbiter_mission;
    LoadProgressOnce();
    int clamped = std::clamp(missionId, 0, static_cast<int>(MissionId::Count) - 1);
    ResetMissionState(g_mission, static_cast<MissionId>(clamped));
    g_missionResultRecorded = false;
    g_debriefDismissed = false;
    g_hasStartPos = false;
    g_prevThrottle = 0.0;
    g_prevGround = true;
    g_lastContractCleared = nullptr;
    g_smartAssistMode = orbiter_career::SmartAssistMode::Off;
    g_smartAssistAppliedPitch = false;
}

char GetMissionBestRank(int missionId) {
    LoadProgressOnce();
    if (missionId < 0 || missionId >= static_cast<int>(orbiter_mission::MissionId::Count)) return '-';
    return g_bestRank[missionId];
}

int GetMissionBestScore(int missionId) {
    LoadProgressOnce();
    if (missionId < 0 || missionId >= static_cast<int>(orbiter_mission::MissionId::Count)) return 0;
    return g_bestScore[missionId];
}

int GetPilotStreak() {
    LoadProgressOnce();
    return g_pilotStreak;
}

int GetPilotXp() {
    LoadProgressOnce();
    return g_pilotXp;
}

int GetPilotCredits() {
    LoadProgressOnce();
    return g_pilotCredits;
}

int GetPilotLicenseTier() {
    LoadProgressOnce();
    return orbiter_career::GetLicenseTier(g_pilotXp);
}

bool IsContractClaimed(int contractIdx) {
    LoadProgressOnce();
    if (contractIdx < 0 || contractIdx >= orbiter_career::kCareerContractCount) return false;
    return g_contractClaimed[contractIdx];
}

bool ShouldClose() {
    return g_shouldClose;
}

void Shutdown() {
    if (g_controller) {
        SDL_GameControllerClose(g_controller);
        g_controller = nullptr;
    }
}

} // namespace AndroidTouchUI

#endif
