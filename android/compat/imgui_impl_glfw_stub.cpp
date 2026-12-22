// Orbiter Mobile (Android arm64-v8a) - Stage 7 SDL2 ImGui Platform Bridge
// Updates ImGui DisplaySize, FramebufferScale, and DeltaTime from SDL2.
#include "imgui_impl_glfw.h"
#include <imgui/imgui.h>
#include <SDL.h>

extern "C" {
double g_orbiter_android_cursor_x = 0.0;
double g_orbiter_android_cursor_y = 0.0;
}

static SDL_Window *g_imgui_sdl_window = nullptr;
static Uint64 g_imgui_last_time = 0;

bool ImGui_ImplGlfw_InitForOpenGL(GLFWwindow* window, bool install_callbacks) {
    (void)install_callbacks;
    g_imgui_sdl_window = reinterpret_cast<SDL_Window*>(window);
    g_imgui_last_time = 0;
    ImGuiIO &io = ImGui::GetIO();
    io.BackendPlatformName = "imgui_impl_sdl2_android";
    return true;
}

bool ImGui_ImplGlfw_InitForVulkan(GLFWwindow* window, bool install_callbacks) {
    (void)window; (void)install_callbacks;
    return false;
}

bool ImGui_ImplGlfw_InitForOther(GLFWwindow* window, bool install_callbacks) {
    return ImGui_ImplGlfw_InitForOpenGL(window, install_callbacks);
}

void ImGui_ImplGlfw_Shutdown() {
    g_imgui_sdl_window = nullptr;
}

void ImGui_ImplGlfw_NewFrame() {
    ImGuiIO &io = ImGui::GetIO();

    int winW = 0, winH = 0;
    int drawW = 0, drawH = 0;
    if (g_imgui_sdl_window) {
        SDL_GetWindowSize(g_imgui_sdl_window, &winW, &winH);
        SDL_GL_GetDrawableSize(g_imgui_sdl_window, &drawW, &drawH);
    }
    if (winW <= 0 || winH <= 0) {
        winW = (drawW > 0) ? drawW : 1920;
        winH = (drawH > 0) ? drawH : 1080;
    }
    io.DisplaySize = ImVec2(static_cast<float>(winW), static_cast<float>(winH));
    if (winW > 0 && winH > 0 && drawW > 0 && drawH > 0) {
        io.DisplayFramebufferScale = ImVec2(
            static_cast<float>(drawW) / static_cast<float>(winW),
            static_cast<float>(drawH) / static_cast<float>(winH));
    }

    Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 now = SDL_GetPerformanceCounter();
    if (g_imgui_last_time > 0 && now > g_imgui_last_time && freq > 0) {
        float dt = static_cast<float>(static_cast<double>(now - g_imgui_last_time) / static_cast<double>(freq));
        if (dt < (1.0f / 240.0f)) dt = 1.0f / 240.0f;
        if (dt > 0.1f) dt = 0.1f;
        io.DeltaTime = dt;
    } else {
        io.DeltaTime = 1.0f / 60.0f;
    }
    g_imgui_last_time = now;
}

void ImGui_ImplGlfw_InstallCallbacks(GLFWwindow* window) { (void)window; }
void ImGui_ImplGlfw_RestoreCallbacks(GLFWwindow* window) { (void)window; }
void ImGui_ImplGlfw_WindowFocusCallback(GLFWwindow* window, int focused) { (void)window; (void)focused; }
void ImGui_ImplGlfw_CursorEnterCallback(GLFWwindow* window, int entered) { (void)window; (void)entered; }
void ImGui_ImplGlfw_CursorPosCallback(GLFWwindow* window, double x, double y) { (void)window; (void)x; (void)y; }
void ImGui_ImplGlfw_MouseButtonCallback(GLFWwindow* window, int button, int action, int mods) { (void)window; (void)button; (void)action; (void)mods; }
void ImGui_ImplGlfw_ScrollCallback(GLFWwindow* window, double xoffset, double yoffset) { (void)window; (void)xoffset; (void)yoffset; }
void ImGui_ImplGlfw_KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) { (void)window; (void)key; (void)scancode; (void)action; (void)mods; }
void ImGui_ImplGlfw_CharCallback(GLFWwindow* window, unsigned int c) { (void)window; (void)c; }
void ImGui_ImplGlfw_MonitorCallback(GLFWmonitor* monitor, int event) { (void)monitor; (void)event; }
