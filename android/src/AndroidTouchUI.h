#pragma once

#ifdef __ANDROID__

class GUIManager;

namespace AndroidTouchUI {

// Pump SDL2 touch, window, keyboard, and GameController events into ImGui & Orbiter.
void PollEvents(GUIManager *gui, bool splashScreen);

// Render the on-screen mobile flight HUD (throttle, virtual attitude stick, navmodes, warp, camera, Mission Director).
void RenderOverlay(GUIManager *gui);

// Return true if the user requested app termination via SDL_QUIT / Android back-exit.
bool ShouldClose();

// Clean up any opened SDL_GameController handles.
void Shutdown();

// Mission Director & Progression hooks (MVP Fase 1 & Fase 2 Career)
void StartMission(int missionId);
char GetMissionBestRank(int missionId);
int GetMissionBestScore(int missionId);
int GetPilotStreak();
int GetPilotXp();
int GetPilotCredits();
int GetPilotLicenseTier();
bool IsContractClaimed(int contractIdx);

} // namespace AndroidTouchUI

#endif
