# Orbiter Mobile (Android arm64-v8a) Roadmap

Porting **Orbiter Space Flight Simulator** (based on `TheGondos/orbiter` `linux` branch) to Android `arm64-v8a` targeting **Redmi Note 10S** (MediaTek Helio G95, Arm Mali-G76 MC4, Android 13, 1080x2400 AMOLED, ~2.2 GB free RAM).

## Architecture Decisions
- **Base Branch**: `TheGondos/orbiter` (`linux` branch) — already decouples Win32/DirectX into `OVP/OGLClient`, ImGui `DlgLaunchpad`, NanoVG `OGLPad`, and POSIX `<dlfcn.h>`.
- **Graphics API**: **OpenGL ES 3.2** (porting `OVP/OGLClient`). Avoids `ovp-vk` (Vulkan 1.3 required; Mali-G76 MC4 only supports Vulkan 1.1 / GLES 3.2).
- **Windowing & Input**: Replace GLFW 3.3 with **SDL2** (`SDL_main`, multi-touch, virtual controls, `SDL_GameController`, `SDL_Sensor`).
- **UI & MFDs**: Retain **Dear ImGui** (touch-scaled Launchpad + in-flight dialogs) and **NanoVG GLES 3.0** (`OGLPad` for all 10 MFDs + HUD).
- **Audio**: Migrate OpenAL/libsndfile to **miniaudio** (native Android AAudio/OpenSL ES).
- **Textures & Memory**: Target ~60–120 MB base APK using ASTC/ETC2 + `bcdec` CPU fallback for BCn/DXT, with strict planetary LRU tile cache cap (<1.2 GB PSS).

## 8-Stage Plan
1. **Stage 1 (Done)**: 10-track forensic architecture audit.
2. **Stage 2 (Current)**: Android NDK r27c CMake guards, `CMakePresets.json`, GitHub Actions CI, and ARM64 `Log.cpp` `va_copy` + logcat fix.
3. **Stage 3**: Headless `liborbiter_core` on Android `arm64-v8a` + orbital propagation test (VSOP87 + ELP82).
4. **Stage 4**: SDL2 + OpenGL ES 3.2 `OGLClient` bring-up (stars, meshes, `ShuttlePB`, `ISS`, `Mir`, `bcdec`).
5. **Stage 5**: Planetary quadtree terrain/clouds/haze on GLES 3.2 with Mali-G76 LRU cache caps.
6. **Stage 6**: NanoVG GLES 3.0 `Sketchpad` (10 MFDs + HUD), `DeltaGlider`, `miniaudio` Android audio.
7. **Stage 7**: Touch ImGui Launchpad, virtual throttle/RCS joystick, autopilot quick-bar, pinch/orbit camera, Bluetooth gamepad.
8. **Stage 8**: ~60–120 MB APK packaging (Gradle + optional planet pack downloader) & Redmi Note 10S profiling.
