#pragma once
// How far the game's start is, for the start message that the app shows over it; and Skip Start Screen.
#include <cstdint>

#include "input.h"

namespace rt {

enum class Startup {
  Loading,      // nothing yet, or the startup videos
  StartScreen,  // the Start screen is there; with Skip Start Screen: it has been and gone
};
Startup StartupReached();  // any thread

// Skip Start Screen: its START is pressed by itself, once a session. Before boot.
void SetSkipStartScreen(bool on);
// Presses it. At each reading of controller `user`, last.
void StartupPad(uint32_t user, PadState* pad);

// The session ended.
void StartupReset();

}  // namespace rt
