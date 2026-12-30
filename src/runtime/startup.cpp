// The game's start: when its Start screen is there, and Skip Start Screen.
#include "startup.h"

#include <atomic>
#include <chrono>

#include "rt.h"
#include "touch_ui.h"

namespace {
using Clock = std::chrono::steady_clock;
// The splash before it (language_select): cmdLanguageSelectMenuScreen* while there is one (823667A8 sets it, 82366858 clears
// it). START ends it early.
constexpr uint32_t kSplash = 0x831D9D60;
constexpr uint16_t kStart = 0x0010;

std::atomic<bool> g_skip{false};
// The Start screen ("Press START button"): its first dialog, about saving, comes once START has been taken.
std::atomic<bool> g_there{false}, g_past{false};
std::atomic<int64_t> g_since{0};

int64_t Ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count(); }
}  // namespace

// cmdSplatterMenuScreen, the last of the Start screen's parts, is made.
PPC_FUNC_IMPL(__imp__sub_82383710);
PPC_FUNC(sub_82383710) {
  __imp__sub_82383710(ctx, base);
  if (!g_there.exchange(true)) PS_LOG("game", "start screen");
}
// cmdFEDialogScreen is made.
PPC_FUNC_IMPL(__imp__sub_82328C10);
PPC_FUNC(sub_82328C10) {
  if (g_there && !g_past.exchange(true)) PS_LOG("game", "past the start screen");
  __imp__sub_82328C10(ctx, base);
}

namespace rt {

void SetSkipStartScreen(bool on) { g_skip = on; }

Startup StartupReached() { return (g_skip ? g_past : g_there) ? Startup::StartScreen : Startup::Loading; }

void StartupPad(uint32_t user, PadState* pad) {
  if (!g_skip || g_past || user != 0) return;
  if (!g_there && !Ld32(kSplash)) {
    g_since = 0;
    return;
  }
  // Half a second for it to take input, then START for 0.12 s, again every 0.8 s until it goes.
  int64_t since = g_since;
  if (!since) g_since = since = Ms();
  const int64_t t = Ms() - since - 500;
  pad->connected = true;
  pad->buttons = t >= 0 && t % 800 < 120 ? kStart : 0;
}

void StartupReset() {
  g_there = g_past = false;
  g_since = 0;
}

}  // namespace rt
