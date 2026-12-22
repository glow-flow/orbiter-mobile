#pragma once

#ifdef __ANDROID__

class GUIManager;

namespace AndroidTouchUI {

// Pump SDL2 touch, window, keyboard, and GameController events into ImGui & Orbiter.
void PollEvents(GUIManager *gui, bool splashScreen);

// Render the on-screen mobile flight HUD (throttle, virtual attitude stick, navmodes, warp, camera).
void RenderOverlay(GUIManager *gui);

// Return true if the user requested app termination via SDL_QUIT / Android back-exit.
bool ShouldClose();

// Clean up any opened SDL_GameController handles.
void Shutdown();

} // namespace AndroidTouchUI

#endif
