// Orbiter Mobile (Android arm64-v8a) - Stage 3 ImGui GLFW Backend Stub
// Replaced by imgui_impl_sdl2.cpp in Stage 4.
#include "imgui_impl_glfw.h"

bool ImGui_ImplGlfw_InitForOpenGL(GLFWwindow* window, bool install_callbacks) {
    (void)window; (void)install_callbacks;
    return true;
}

bool ImGui_ImplGlfw_InitForVulkan(GLFWwindow* window, bool install_callbacks) {
    (void)window; (void)install_callbacks;
    return false;
}

bool ImGui_ImplGlfw_InitForOther(GLFWwindow* window, bool install_callbacks) {
    (void)window; (void)install_callbacks;
    return true;
}

void ImGui_ImplGlfw_Shutdown() {}
void ImGui_ImplGlfw_NewFrame() {}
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
