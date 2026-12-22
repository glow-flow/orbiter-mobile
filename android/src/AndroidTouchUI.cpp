#ifdef __ANDROID__

#include "AndroidTouchUI.h"
#include <SDL.h>
#include "GUIManager.h"
#include "Orbiter.h"
#include "OrbiterAPI.h"
#include "VesselAPI.h"
#include <imgui/imgui.h>
#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

extern Orbiter *g_pOrbiter;

namespace AndroidTouchUI {

namespace {

constexpr const char *LOG_TAG = "OrbiterTouchUI";

struct FingerTrack {
    bool active = false;
    SDL_FingerID id = 0;
    float startX = 0.0f;
    float startY = 0.0f;
    float x = 0.0f;
    float y = 0.0f;
    bool capturedByImGui = false;
    bool draggingCamera = false;
};

constexpr int MAX_FINGERS = 4;
FingerTrack g_fingers[MAX_FINGERS];

bool g_pinchActive = false;
float g_lastPinchDist = 0.0f;
bool g_shouldClose = false;
bool g_overlayVisible = true;
bool g_gamepadSubsysInit = false;
SDL_GameController *g_controller = nullptr;

// Virtual stick state (range -1..+1)
float g_stickX = 0.0f;
float g_stickY = 0.0f;
bool g_stickActive = false;
int g_rollCmd = 0; // -1 left, 0 none, +1 right
int g_throttleMode = 0; // 0 = Main, 1 = Hover, 2 = Retro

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

int CountWorldFingers(int &idxA, int &idxB) {
    int count = 0;
    idxA = -1;
    idxB = -1;
    for (int i = 0; i < MAX_FINGERS; ++i) {
        if (g_fingers[i].active && !g_fingers[i].capturedByImGui) {
            if (count == 0) idxA = i;
            else if (count == 1) idxB = i;
            ++count;
        }
    }
    return count;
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

void SendKeyTap(unsigned int oapiKey) {
    if (!g_pOrbiter) return;
    g_pOrbiter->KeyCallback(oapiKey, static_cast<char>(0x80));
    g_pOrbiter->KeyCallback(oapiKey, 0x00);
}

void StepTimeWarp(bool faster) {
    double cur = oapiGetTimeAcceleration();
    static constexpr double kWarps[] = {0.1, 1.0, 10.0, 100.0, 1000.0, 10000.0};
    constexpr int kCount = static_cast<int>(sizeof(kWarps) / sizeof(kWarps[0]));
    int best = 1;
    double bestDiff = 1e18;
    for (int i = 0; i < kCount; ++i) {
        double d = std::fabs(cur - kWarps[i]);
        if (d < bestDiff) {
            bestDiff = d;
            best = i;
        }
    }
    int next = faster ? std::min(best + 1, kCount - 1) : std::max(best - 1, 0);
    oapiSetTimeAcceleration(kWarps[next]);
}

void CycleAttitudeMode(VESSEL *v) {
    if (!v) return;
    OBJHANDLE h = v->GetHandle();
    int mode = oapiGetAttitudeMode(h);
    int next = (mode + 1) % 3; // 0=OFF -> 1=ROT -> 2=LIN -> 0=OFF
    oapiSetAttitudeMode(h, next);
}

float ApplyDeadzone(Sint16 raw, float dz = 0.16f) {
    float v = static_cast<float>(raw) / 32767.0f;
    if (std::fabs(v) < dz) return 0.0f;
    float sign = (v < 0.0f) ? -1.0f : 1.0f;
    return sign * (std::fabs(v) - dz) / (1.0f - dz);
}

void ApplyAttitudeAxes(VESSEL *v, float pitchCmd, float yawCmd, float rollCmd) {
    if (!v) return;
    int attMode = oapiGetAttitudeMode(v->GetHandle());
    if (attMode == 0) {
        if (std::fabs(pitchCmd) > 0.01f || std::fabs(yawCmd) > 0.01f || std::fabs(rollCmd) > 0.01f) {
            oapiSetAttitudeMode(v->GetHandle(), 1);
            attMode = 1;
        } else {
            return;
        }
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

    float lx = ApplyDeadzone(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_LEFTX));
    float ly = ApplyDeadzone(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_LEFTY));
    float rx = ApplyDeadzone(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_RIGHTX));
    float r2 = static_cast<float>(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) / 32767.0f;
    float l2 = static_cast<float>(SDL_GameControllerGetAxis(g_controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT)) / 32767.0f;

    if (!g_stickActive && g_rollCmd == 0) {
        ApplyAttitudeAxes(v, -ly, lx, rx);
    }
    if (r2 > 0.05f) {
        v->SetThrusterGroupLevel(THGROUP_MAIN, std::clamp(static_cast<double>(r2), 0.0, 1.0));
    }
    if (l2 > 0.05f) {
        v->SetThrusterGroupLevel(THGROUP_RETRO, std::clamp(static_cast<double>(l2), 0.0, 1.0));
    }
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
    ImGuiIO &io = ImGui::GetIO();

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
            case SDL_APP_TERMINATING:
                g_shouldClose = true;
                break;

            case SDL_WINDOWEVENT:
                if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                    ev.window.event == SDL_WINDOWEVENT_RESIZED) {
                    if (gui) {
                        gui->framebuffer_size_callback(gui->hRenderWnd, ev.window.data1, ev.window.data2);
                    }
                    GetScreenSize(gui, screenW, screenH);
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
                glfwSetCursorPos(gui ? gui->hRenderWnd : nullptr, px, py);
                int slot = AllocFinger(ev.tfinger.fingerId);
                if (slot >= 0) {
                    g_fingers[slot].startX = px;
                    g_fingers[slot].startY = py;
                    g_fingers[slot].x = px;
                    g_fingers[slot].y = py;
                    // Feed primary finger to Dear ImGui
                    io.AddMousePosEvent(px, py);
                    io.AddMouseButtonEvent(0, true);
                    g_fingers[slot].capturedByImGui = io.WantCaptureMouse;
                }
                int a, b;
                if (CountWorldFingers(a, b) >= 2) {
                    float dx = g_fingers[a].x - g_fingers[b].x;
                    float dy = g_fingers[a].y - g_fingers[b].y;
                    g_lastPinchDist = std::sqrt(dx * dx + dy * dy);
                    g_pinchActive = true;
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

                if (g_fingers[slot].capturedByImGui) {
                    io.AddMousePosEvent(px, py);
                    break;
                }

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
                } else if (worldCount == 1 && slot == a && g_pOrbiter) {
                    float moveDist = std::hypot(px - g_fingers[slot].startX, py - g_fingers[slot].startY);
                    if (!g_fingers[slot].draggingCamera && moveDist >= 12.0f) {
                        g_fingers[slot].draggingCamera = true;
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

            case SDL_FINGERUP: {
                float px = ev.tfinger.x * screenW;
                float py = ev.tfinger.y * screenH;
                int slot = FindFinger(ev.tfinger.fingerId);
                if (slot >= 0) {
                    if (g_fingers[slot].capturedByImGui) {
                        io.AddMousePosEvent(px, py);
                        io.AddMouseButtonEvent(0, false);
                    } else if (g_pOrbiter) {
                        if (g_fingers[slot].draggingCamera) {
                            g_pOrbiter->MouseEvent(oapi::MOUSE_RBUTTONUP, oapi::MOUSE_NONE, px, py);
                        } else if (!g_pinchActive) {
                            // Short tap -> left click (MFD / 2D panel / VC interaction)
                            g_pOrbiter->MouseEvent(oapi::MOUSE_LBUTTONDOWN, oapi::MOUSE_NONE, px, py);
                            g_pOrbiter->MouseEvent(oapi::MOUSE_LBUTTONUP, oapi::MOUSE_NONE, px, py);
                        }
                    }
                    g_fingers[slot].active = false;
                }
                int a, b;
                if (CountWorldFingers(a, b) < 2) {
                    g_pinchActive = false;
                }
                break;
            }

            case SDL_KEYDOWN:
                if (ev.key.keysym.scancode == SDL_SCANCODE_AC_BACK) {
                    // Android hardware/gesture Back toggles pause menu or overlay
                    oapiSetPause(!oapiGetPause());
                }
                break;

            default:
                break;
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

    const ImGuiWindowFlags hudFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_AlwaysAutoResize;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.06f, 0.08f, 0.12f, 0.58f));

    // Compact top-right toggle pill (always accessible)
    ImGui::SetNextWindowPos(ImVec2(w - 14.0f, 14.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    if (ImGui::Begin("##MobileCtrlToggle", nullptr, hudFlags)) {
        if (ImGui::Button(g_overlayVisible ? "HIDE" : "CTRL", ImVec2(76.0f, 44.0f))) {
            g_overlayVisible = !g_overlayVisible;
        }
    }
    ImGui::End();

    if (!g_overlayVisible) {
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        return;
    }

    // 1. Top Flight Bar: Navmodes, RCS mode, Camera, HUD, Time Warp, Pause
    ImGui::SetNextWindowPos(ImVec2(w * 0.5f, 14.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    if (ImGui::Begin("##MobileTopBar", nullptr, hudFlags)) {
        auto navBtn = [&](const char *label, int mode) {
            bool active = v->GetNavmodeState(mode);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.32f, 0.90f));
            if (ImGui::Button(label, ImVec2(66.0f, 42.0f))) {
                v->ToggleNavmode(mode);
            }
            if (active) ImGui::PopStyleColor();
            ImGui::SameLine();
        };

        navBtn("KILL", NAVMODE_KILLROT);
        navBtn("PRO",  NAVMODE_PROGRADE);
        navBtn("RET",  NAVMODE_RETROGRADE);
        navBtn("NML",  NAVMODE_NORMAL);
        navBtn("HLVL", NAVMODE_HLEVEL);

        int attMode = oapiGetAttitudeMode(v->GetHandle());
        const char *rcsLabel = (attMode == 1) ? "RCS:ROT" : (attMode == 2 ? "RCS:LIN" : "RCS:OFF");
        if (ImGui::Button(rcsLabel, ImVec2(92.0f, 42.0f))) {
            CycleAttitudeMode(v);
        }
        ImGui::SameLine();
        if (ImGui::Button("CAM", ImVec2(62.0f, 42.0f))) {
            SendKeyTap(OAPI_KEY_F1);
        }
        ImGui::SameLine();
        if (ImGui::Button("HUD", ImVec2(62.0f, 42.0f))) {
            SendKeyTap(OAPI_KEY_H);
        }
        ImGui::SameLine();
        if (ImGui::Button("T-", ImVec2(48.0f, 42.0f))) {
            StepTimeWarp(false);
        }
        ImGui::SameLine();
        char warpBuf[24];
        double warp = oapiGetTimeAcceleration();
        if (warp < 1.0) std::snprintf(warpBuf, sizeof(warpBuf), "%.1fx", warp);
        else std::snprintf(warpBuf, sizeof(warpBuf), "%.0fx", warp);
        if (ImGui::Button(warpBuf, ImVec2(68.0f, 42.0f))) {
            oapiSetTimeAcceleration(1.0);
        }
        ImGui::SameLine();
        if (ImGui::Button("T+", ImVec2(48.0f, 42.0f))) {
            StepTimeWarp(true);
        }
        ImGui::SameLine();
        bool paused = oapiGetPause();
        if (paused) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.25f, 0.20f, 0.90f));
        if (ImGui::Button(paused ? "PLAY" : "PAUSE", ImVec2(76.0f, 42.0f))) {
            oapiSetPause(!paused);
        }
        if (paused) ImGui::PopStyleColor();
    }
    ImGui::End();

    // 2. Left Panel: Vertical Throttle (Main / Hover / Retro)
    const float panelMargin = 20.0f;
    ImGui::SetNextWindowPos(ImVec2(panelMargin, h - panelMargin), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    if (ImGui::Begin("##MobileThrottle", nullptr, hudFlags)) {
        const char *modeNames[3] = {"MAIN", "HOVR", "RTR"};
        THGROUP_TYPE groups[3] = {THGROUP_MAIN, THGROUP_HOVER, THGROUP_RETRO};
        if (ImGui::Button(modeNames[g_throttleMode], ImVec2(84.0f, 40.0f))) {
            g_throttleMode = (g_throttleMode + 1) % 3;
        }
        THGROUP_TYPE activeGroup = groups[g_throttleMode];
        float level = static_cast<float>(v->GetThrusterGroupLevel(activeGroup));
        float sliderH = std::clamp(h * 0.34f, 160.0f, 320.0f);
        if (ImGui::VSliderFloat("##Thr", ImVec2(84.0f, sliderH), &level, 0.0f, 1.0f, "%.0f%%")) {
            v->SetThrusterGroupLevel(activeGroup, static_cast<double>(level));
        }
        if (ImGui::Button("MAX", ImVec2(84.0f, 38.0f))) {
            v->SetThrusterGroupLevel(activeGroup, 1.0);
        }
        if (ImGui::Button("CUT", ImVec2(84.0f, 38.0f))) {
            v->SetThrusterGroupLevel(THGROUP_MAIN, 0.0);
            v->SetThrusterGroupLevel(THGROUP_HOVER, 0.0);
            v->SetThrusterGroupLevel(THGROUP_RETRO, 0.0);
        }
    }
    ImGui::End();

    // 3. Right Panel: Virtual Attitude / Translation Pad + Roll buttons
    const float padSize = std::clamp(h * 0.28f, 150.0f, 240.0f);
    ImGui::SetNextWindowPos(ImVec2(w - panelMargin, h - panelMargin), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    if (ImGui::Begin("##MobileStick", nullptr, hudFlags)) {
        // Roll Left / Right buttons above the pad
        g_rollCmd = 0;
        ImGui::Button("ROLL L", ImVec2(padSize * 0.48f, 40.0f));
        if (ImGui::IsItemActive()) g_rollCmd = -1;
        ImGui::SameLine();
        ImGui::Button("ROLL R", ImVec2(padSize * 0.48f, 40.0f));
        if (ImGui::IsItemActive()) g_rollCmd = +1;

        ImVec2 padOrigin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##AttPad", ImVec2(padSize, padSize));
        bool active = ImGui::IsItemActive();

        ImVec2 center(padOrigin.x + padSize * 0.5f, padOrigin.y + padSize * 0.5f);
        float radius = padSize * 0.46f;

        if (active) {
            ImVec2 mp = io.MousePos;
            float dx = (mp.x - center.x) / radius;
            float dy = (mp.y - center.y) / radius;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len > 1.0f) {
                dx /= len;
                dy /= len;
            }
            g_stickX = dx;
            g_stickY = dy;
            g_stickActive = true;
            ApplyAttitudeAxes(v, -g_stickY, g_stickX, static_cast<float>(g_rollCmd));
        } else {
            if (g_stickActive || g_rollCmd != 0) {
                g_stickX = 0.0f;
                g_stickY = 0.0f;
                g_stickActive = false;
                ApplyAttitudeAxes(v, 0.0f, 0.0f, static_cast<float>(g_rollCmd));
            }
        }

        // Draw pad ring, crosshair, and thumb nub
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(center, radius, IM_COL32(20, 28, 42, 160), 40);
        dl->AddCircle(center, radius, IM_COL32(90, 175, 255, 190), 40, 2.0f);
        dl->AddLine(ImVec2(center.x - radius * 0.7f, center.y), ImVec2(center.x + radius * 0.7f, center.y), IM_COL32(255, 255, 255, 55), 1.0f);
        dl->AddLine(ImVec2(center.x, center.y - radius * 0.7f), ImVec2(center.x, center.y + radius * 0.7f), IM_COL32(255, 255, 255, 55), 1.0f);

        ImVec2 nub(center.x + g_stickX * radius * 0.75f, center.y + g_stickY * radius * 0.75f);
        dl->AddCircleFilled(nub, radius * 0.24f, active ? IM_COL32(80, 200, 255, 235) : IM_COL32(160, 185, 215, 180), 24);
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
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
