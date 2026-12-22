// Orbiter Mobile (Android arm64-v8a) - Stage 3 Headless GLFW Compatibility Shim
// Provides opaque types and no-op stubs so libOrbiter.so core physics compiles
// cleanly with Android NDK before Stage 4 replaces windowing/input with SDL2.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef GL_TRUE
#define GL_TRUE  1
#define GL_FALSE 0
#endif

#define GLFW_TRUE  1
#define GLFW_FALSE 0

#define GLFW_RELEASE 0
#define GLFW_PRESS   1
#define GLFW_REPEAT  2

#define GLFW_CONNECTED    0x00040001
#define GLFW_DISCONNECTED 0x00040002

#define GLFW_HAT_CENTERED   0
#define GLFW_HAT_UP         1
#define GLFW_HAT_RIGHT      2
#define GLFW_HAT_DOWN       4
#define GLFW_HAT_LEFT       8
#define GLFW_HAT_RIGHT_UP   (GLFW_HAT_RIGHT | GLFW_HAT_UP)
#define GLFW_HAT_RIGHT_DOWN (GLFW_HAT_RIGHT | GLFW_HAT_DOWN)
#define GLFW_HAT_LEFT_UP    (GLFW_HAT_LEFT  | GLFW_HAT_UP)
#define GLFW_HAT_LEFT_DOWN  (GLFW_HAT_LEFT  | GLFW_HAT_DOWN)

#define GLFW_KEY_UNKNOWN            -1
#define GLFW_KEY_SPACE              32
#define GLFW_KEY_APOSTROPHE         39
#define GLFW_KEY_COMMA              44
#define GLFW_KEY_MINUS              45
#define GLFW_KEY_PERIOD             46
#define GLFW_KEY_SLASH              47
#define GLFW_KEY_0                  48
#define GLFW_KEY_1                  49
#define GLFW_KEY_2                  50
#define GLFW_KEY_3                  51
#define GLFW_KEY_4                  52
#define GLFW_KEY_5                  53
#define GLFW_KEY_6                  54
#define GLFW_KEY_7                  55
#define GLFW_KEY_8                  56
#define GLFW_KEY_9                  57
#define GLFW_KEY_SEMICOLON          59
#define GLFW_KEY_EQUAL              61
#define GLFW_KEY_A                  65
#define GLFW_KEY_B                  66
#define GLFW_KEY_C                  67
#define GLFW_KEY_D                  68
#define GLFW_KEY_E                  69
#define GLFW_KEY_F                  70
#define GLFW_KEY_G                  71
#define GLFW_KEY_H                  72
#define GLFW_KEY_I                  73
#define GLFW_KEY_J                  74
#define GLFW_KEY_K                  75
#define GLFW_KEY_L                  76
#define GLFW_KEY_M                  77
#define GLFW_KEY_N                  78
#define GLFW_KEY_O                  79
#define GLFW_KEY_P                  80
#define GLFW_KEY_Q                  81
#define GLFW_KEY_R                  82
#define GLFW_KEY_S                  83
#define GLFW_KEY_T                  84
#define GLFW_KEY_U                  85
#define GLFW_KEY_V                  86
#define GLFW_KEY_W                  87
#define GLFW_KEY_X                  88
#define GLFW_KEY_Y                  89
#define GLFW_KEY_Z                  90
#define GLFW_KEY_LEFT_BRACKET       91
#define GLFW_KEY_BACKSLASH          92
#define GLFW_KEY_RIGHT_BRACKET      93
#define GLFW_KEY_GRAVE_ACCENT       96
#define GLFW_KEY_ESCAPE             256
#define GLFW_KEY_ENTER              257
#define GLFW_KEY_TAB                258
#define GLFW_KEY_BACKSPACE          259
#define GLFW_KEY_INSERT             260
#define GLFW_KEY_DELETE             261
#define GLFW_KEY_RIGHT              262
#define GLFW_KEY_LEFT               263
#define GLFW_KEY_DOWN               264
#define GLFW_KEY_UP                 265
#define GLFW_KEY_PAGE_UP            266
#define GLFW_KEY_PAGE_DOWN          267
#define GLFW_KEY_HOME               268
#define GLFW_KEY_END                269
#define GLFW_KEY_CAPS_LOCK          280
#define GLFW_KEY_SCROLL_LOCK        281
#define GLFW_KEY_NUM_LOCK           282
#define GLFW_KEY_PRINT_SCREEN       283
#define GLFW_KEY_PAUSE              284
#define GLFW_KEY_F1                 290
#define GLFW_KEY_F2                 291
#define GLFW_KEY_F3                 292
#define GLFW_KEY_F4                 293
#define GLFW_KEY_F5                 294
#define GLFW_KEY_F6                 295
#define GLFW_KEY_F7                 296
#define GLFW_KEY_F8                 297
#define GLFW_KEY_F9                 298
#define GLFW_KEY_F10                299
#define GLFW_KEY_F11                300
#define GLFW_KEY_F12                301
#define GLFW_KEY_KP_0               320
#define GLFW_KEY_KP_1               321
#define GLFW_KEY_KP_2               322
#define GLFW_KEY_KP_3               323
#define GLFW_KEY_KP_4               324
#define GLFW_KEY_KP_5               325
#define GLFW_KEY_KP_6               326
#define GLFW_KEY_KP_7               327
#define GLFW_KEY_KP_8               328
#define GLFW_KEY_KP_9               329
#define GLFW_KEY_KP_DECIMAL         330
#define GLFW_KEY_KP_DIVIDE          331
#define GLFW_KEY_KP_MULTIPLY        332
#define GLFW_KEY_KP_SUBTRACT        333
#define GLFW_KEY_KP_ADD             334
#define GLFW_KEY_KP_ENTER           335
#define GLFW_KEY_KP_EQUAL           336
#define GLFW_KEY_LEFT_SHIFT         340
#define GLFW_KEY_LEFT_CONTROL       341
#define GLFW_KEY_LEFT_ALT           342
#define GLFW_KEY_LEFT_SUPER         343
#define GLFW_KEY_RIGHT_SHIFT        344
#define GLFW_KEY_RIGHT_CONTROL      345
#define GLFW_KEY_RIGHT_ALT          346
#define GLFW_KEY_RIGHT_SUPER        347
#define GLFW_KEY_MENU               348
#define GLFW_KEY_LAST               GLFW_KEY_MENU

#define GLFW_MOD_SHIFT   0x0001
#define GLFW_MOD_CONTROL 0x0002
#define GLFW_MOD_ALT     0x0004
#define GLFW_MOD_SUPER   0x0008

#define GLFW_MOUSE_BUTTON_1     0
#define GLFW_MOUSE_BUTTON_2     1
#define GLFW_MOUSE_BUTTON_3     2
#define GLFW_MOUSE_BUTTON_LEFT  GLFW_MOUSE_BUTTON_1
#define GLFW_MOUSE_BUTTON_RIGHT GLFW_MOUSE_BUTTON_2

#define GLFW_JOYSTICK_1    0
#define GLFW_JOYSTICK_LAST 15

#define GLFW_CURSOR          0x00033001
#define GLFW_CURSOR_NORMAL   0x00034001
#define GLFW_CURSOR_HIDDEN   0x00034002
#define GLFW_CURSOR_DISABLED 0x00034003

#define GLFW_AUTO_ICONIFY         0x00020006
#define GLFW_FOCUS_ON_SHOW        0x0002000C
#define GLFW_DEPTH_BITS           0x00021005
#define GLFW_STENCIL_BITS         0x00021006
#define GLFW_DOUBLEBUFFER         0x00021010
#define GLFW_JOYSTICK_HAT_BUTTONS 0x00050001

typedef struct GLFWwindow GLFWwindow;
typedef struct GLFWmonitor GLFWmonitor;

typedef struct GLFWvidmode {
    int width;
    int height;
    int redBits;
    int greenBits;
    int blueBits;
    int refreshRate;
} GLFWvidmode;

typedef struct GLFWimage {
    int width;
    int height;
    unsigned char* pixels;
} GLFWimage;

typedef void (*GLFWcursorposfun)(GLFWwindow*, double, double);
typedef void (*GLFWmousebuttonfun)(GLFWwindow*, int, int, int);
typedef void (*GLFWscrollfun)(GLFWwindow*, double, double);
typedef void (*GLFWkeyfun)(GLFWwindow*, int, int, int, int);
typedef void (*GLFWframebuffersizefun)(GLFWwindow*, int, int);
typedef void (*GLFWjoystickfun)(int, int);

static inline int glfwInit(void) { return GLFW_TRUE; }
static inline void glfwTerminate(void) {}
static inline void glfwInitHint(int hint, int value) { (void)hint; (void)value; }
static inline void glfwWindowHint(int hint, int value) { (void)hint; (void)value; }
static inline void glfwPollEvents(void) {}

static inline GLFWmonitor* glfwGetPrimaryMonitor(void) { return NULL; }
static inline GLFWmonitor** glfwGetMonitors(int* count) { if (count) *count = 0; return NULL; }
static inline const char* glfwGetMonitorName(GLFWmonitor* monitor) { (void)monitor; return "AndroidDisplay"; }
static inline void glfwGetMonitorPhysicalSize(GLFWmonitor* monitor, int* w, int* h) { (void)monitor; if (w) *w = 70; if (h) *h = 150; }
static inline void glfwGetMonitorPos(GLFWmonitor* monitor, int* x, int* y) { (void)monitor; if (x) *x = 0; if (y) *y = 0; }
static inline void glfwGetMonitorWorkarea(GLFWmonitor* monitor, int* x, int* y, int* w, int* h) {
    (void)monitor;
    if (x) *x = 0;
    if (y) *y = 0;
    if (w) *w = 2400;
    if (h) *h = 1080;
}
static inline const GLFWvidmode* glfwGetVideoMode(GLFWmonitor* monitor) {
    static GLFWvidmode mode = { 2400, 1080, 8, 8, 8, 60 };
    (void)monitor;
    return &mode;
}
static inline const GLFWvidmode* glfwGetVideoModes(GLFWmonitor* monitor, int* count) {
    if (count) *count = 1;
    return glfwGetVideoMode(monitor);
}

static inline void glfwSetWindowShouldClose(GLFWwindow* w, int value) { (void)w; (void)value; }
static inline int glfwWindowShouldClose(GLFWwindow* w) { (void)w; return 0; }
static inline void glfwSetInputMode(GLFWwindow* w, int mode, int value) { (void)w; (void)mode; (void)value; }
static inline void glfwSetWindowIcon(GLFWwindow* w, int count, const GLFWimage* images) { (void)w; (void)count; (void)images; }
static inline GLFWmonitor* glfwGetWindowMonitor(GLFWwindow* w) { (void)w; return NULL; }
static inline void glfwSetWindowMonitor(GLFWwindow* w, GLFWmonitor* m, int x, int y, int width, int height, int rate) {
    (void)w; (void)m; (void)x; (void)y; (void)width; (void)height; (void)rate;
}
static inline void glfwGetWindowPos(GLFWwindow* w, int* x, int* y) { (void)w; if (x) *x = 0; if (y) *y = 0; }
static inline void glfwGetWindowSize(GLFWwindow* w, int* width, int* height) { (void)w; if (width) *width = 2400; if (height) *height = 1080; }
static inline void glfwSetWindowSize(GLFWwindow* w, int width, int height) { (void)w; (void)width; (void)height; }

extern double g_orbiter_android_cursor_x;
extern double g_orbiter_android_cursor_y;
static inline void glfwGetCursorPos(GLFWwindow* w, double* x, double* y) {
    (void)w;
    if (x) *x = g_orbiter_android_cursor_x;
    if (y) *y = g_orbiter_android_cursor_y;
}
static inline void glfwSetCursorPos(GLFWwindow* w, double x, double y) {
    (void)w;
    g_orbiter_android_cursor_x = x;
    g_orbiter_android_cursor_y = y;
}
static inline double glfwGetTime(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
static inline int glfwGetKey(GLFWwindow* w, int key) { (void)w; (void)key; return GLFW_RELEASE; }

static inline GLFWcursorposfun glfwSetCursorPosCallback(GLFWwindow* w, GLFWcursorposfun cb) { (void)w; (void)cb; return NULL; }
static inline GLFWkeyfun glfwSetKeyCallback(GLFWwindow* w, GLFWkeyfun cb) { (void)w; (void)cb; return NULL; }
static inline GLFWmousebuttonfun glfwSetMouseButtonCallback(GLFWwindow* w, GLFWmousebuttonfun cb) { (void)w; (void)cb; return NULL; }
static inline GLFWscrollfun glfwSetScrollCallback(GLFWwindow* w, GLFWscrollfun cb) { (void)w; (void)cb; return NULL; }
static inline GLFWframebuffersizefun glfwSetFramebufferSizeCallback(GLFWwindow* w, GLFWframebuffersizefun cb) { (void)w; (void)cb; return NULL; }
static inline GLFWjoystickfun glfwSetJoystickCallback(GLFWjoystickfun cb) { (void)cb; return NULL; }

static inline int glfwJoystickPresent(int jid) { (void)jid; return GLFW_FALSE; }
static inline const char* glfwGetJoystickGUID(int jid) { (void)jid; return ""; }
static inline const char* glfwGetJoystickName(int jid) { (void)jid; return ""; }
static inline const float* glfwGetJoystickAxes(int jid, int* count) { (void)jid; if (count) *count = 0; return NULL; }
static inline const unsigned char* glfwGetJoystickButtons(int jid, int* count) { (void)jid; if (count) *count = 0; return NULL; }
static inline const unsigned char* glfwGetJoystickHats(int jid, int* count) { (void)jid; if (count) *count = 0; return NULL; }

#ifdef __cplusplus
}
#endif
