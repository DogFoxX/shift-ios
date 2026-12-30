// Whether the car is driven, and what its gauges show (gyro.h's Driving(), driving.h, touch_drive.h).
//
// Shift's in-game section (MWL::SMS::CInGameSection, the pointer at 831D364C) has the race's phase at +2CC and its
// pause at +13D0 (its SetPaused, 82F5D4B8) and +13D4 (the replay's). While a race is on, the HUD's update (82F92990)
// goes through the player's car every frame; the physics object that it hands to the turbo gauge's update (82F7A690)
// is the one its other gauges are read from too.
#include "driving.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "gyro.h"
#include "rt.h"
#include "touch_drive.h"
#include "touch_ui.h"

namespace {
using Clock = std::chrono::steady_clock;

constexpr uint32_t kInGameSection = 0x831D364C, kPhase = 0x2CC, kPaused = 0x13D0, kReplayPaused = 0x13D4;

uint32_t Word(uint32_t a) {
  uint32_t v;
  memcpy(&v, rt::Host(a), 4);
  return __builtin_bswap32(v);
}
float Float(uint32_t a) {
  const uint32_t v = Word(a);
  float f;
  memcpy(&f, &v, 4);
  return f;
}

// The profile's options (82FC3170 of 82FC3598): +8DC is the speed's unit, 1 for km/h.
constexpr uint32_t kProfile = 0x83208C20, kUnits = 0x8DC;

std::atomic<bool> g_holdPaused{false};
std::atomic<int64_t> g_startUntil{0};
std::atomic<int64_t> g_hudAt{0};  // the last HUD update with a car, in Clock ticks

#ifndef __APPLE__
// PS_DRIVE_LOG=1 (desktop): the section's phase and pause as they change; 2: also the car's small whole numbers.
void LogState(uint32_t car) {
  static const int level = getenv("PS_DRIVE_LOG") ? atoi(getenv("PS_DRIVE_LOG")) : 0;
  if (!level) return;
  static int shown = 0;
  if (++shown % 30 == 0)
    PS_LOG("drive", "speed %.1f m/s, revs %.0f, nitrous %u %.2f",
           double(std::hypot(Float(car + 0x1C), Float(car + 0x20), Float(car + 0x24))), double(Float(car + 0x44)), Word(car + 0x6BC),
           double(Float(car + 0x6C4)));
  // PS_DRIVE_LOG=2: the car's memory (from A40 before the physics object, 8 KB) at every frame, into drive.bin.
  if (level < 2) return;
  static FILE* f = fopen("drive.bin", "wb");
  if (f) fwrite(rt::Host(car - 0xA40), 1, 0x2000, f);
}
#endif
}  // namespace

namespace {
void Put(uint32_t a, uint32_t v) {
  v = __builtin_bswap32(v);
  memcpy(rt::Host(a), &v, 4);
}
int64_t Now() { return Clock::now().time_since_epoch().count(); }

// The gauges of the player's car, for the app's speedometer.
void ReadGauges(uint32_t car) {
  rt::DriveGauges g;
  g.controls = g.speedo = true;
  const uint32_t profile = Word(kProfile);
  g.kmh = !profile || Word(profile + kUnits) == 1;
  g.speed = std::hypot(Float(car + 0x1C), Float(car + 0x20), Float(car + 0x24)) * (g.kmh ? 3.6f : 2.24f);  // (the game's own factors)
  g.gear = std::clamp(int(Word(car + 0x40)) + 1, 0, 9);
  g.hasNitrous = Word(car + 0x6BC) != 0;
  g.nitrous = g.hasNitrous ? std::clamp(Float(car + 0x6C4), 0.f, 1.f) : 0.f;
  rt::SetTouchGauges(g);
}

// The HUD's sheets stand in front of the camera, in metres: a list at the HUD's +E4, +D8 of them, each with its name,
// then at +C where it is (x, y, z), and from +24 on that for nine kinds of view.
//
// Played by touch, the app's speedometer and the bottle on its accelerator take the place of the game's gauges, gear,
// speed, driving aids and nitrous (one set for each view): those are out of sight, far below. The map ("PDA") is where
// the thumb steers: it goes higher, above the steering controls.
constexpr float kMapUp = 0.028f, kAway = -10;
void PlaceSheets(uint32_t hud, bool touch) {
  struct Moved {
    uint32_t sheet;
    float by, was[10];
  };
  static uint32_t of = 0;
  static std::vector<Moved> moved;
  if (of != hud) of = hud, moved.clear();  // (another race's: those sheets are gone)
  auto at = [](uint32_t sheet, int i) { return sheet + (i ? 0x28 + (i - 1) * 12 : 0x10); };
  auto put = [&](const Moved& m, float by) {
    for (int i = 0; i < 10; i++) {
      const float y = m.was[i] + by;
      uint32_t v;
      memcpy(&v, &y, 4);
      Put(at(m.sheet, i), v);
    }
  };
  if (!touch) {
    for (const Moved& m : moved) put(m, 0);
    moved.clear();
    return;
  }
  if (moved.empty()) {
    const uint32_t n = Word(hud + 0xD8), list = Word(hud + 0xE4);
    for (uint32_t i = 0; list && i < n && i < 64; i++) {
      const uint32_t sheet = Word(list + i * 4), name = sheet ? Word(sheet) : 0;
      if (!name) continue;
      const char* s = reinterpret_cast<const char*>(rt::Host(name));
      Moved m{sheet, 0, {}};
      if (!strcmp(s, "PDA")) m.by = kMapUp;
      else
        for (const char* gone : {"Gauge", "Speed", "Gear", "Needle", "Display", "HUD_NOS"})
          if (!strncmp(s, gone, strlen(gone))) m.by = kAway;
      if (!m.by) continue;
      for (int k = 0; k < 10; k++) m.was[k] = Float(at(sheet, k));
      moved.push_back(m);
    }
  }
  for (const Moved& m : moved) put(m, m.by);
}
}  // namespace

// The HUD's update, each frame of a race.
PPC_FUNC_IMPL(__imp__sub_82F92990);
PPC_FUNC(sub_82F92990) {
  const uint32_t hud = ctx.r3.u32;
  __imp__sub_82F92990(ctx, base);
  if (Now() - g_hudAt.load(std::memory_order_relaxed) < Clock::duration(std::chrono::milliseconds(300)).count())
    PlaceSheets(hud, rt::PlayedByTouch());
}

PPC_FUNC_IMPL(__imp__sub_82F7A690);
PPC_FUNC(sub_82F7A690) {
  const uint32_t car = ctx.r4.u32;
  g_hudAt.store(Now(), std::memory_order_relaxed);
  ReadGauges(car);
  // Driven while it should be paused: START, held long enough for the game to see it, and again if it isn't paused by then.
  if (g_holdPaused.load(std::memory_order_relaxed) && rt::Driving()) {
    static std::atomic<int64_t> next{0};
    if (const int64_t now = Now(); now > next.load(std::memory_order_relaxed)) {
      g_startUntil = now + Clock::duration(std::chrono::milliseconds(150)).count();
      next = now + Clock::duration(std::chrono::seconds(1)).count();
    }
  }
#ifndef __APPLE__
  LogState(car);
#endif
  __imp__sub_82F7A690(ctx, base);
}

namespace rt {

bool Driving() {
  const int64_t at = g_hudAt.load(std::memory_order_relaxed);
  if (!at || Clock::duration(Now() - at) > std::chrono::milliseconds(300)) return false;
  const uint32_t section = Word(kInGameSection);
  return section && !Word(section + kPaused) && !Word(section + kReplayPaused);
}

void HoldRacePaused(bool on) { g_holdPaused = on; }

void PressPause(uint32_t user, PadState* pad) {
  if (user == 0 && Now() < g_startUntil.load(std::memory_order_relaxed)) pad->connected = true, pad->buttons |= kPadStart;
}

void DrivingReset() {
  g_hudAt = g_startUntil = 0;
  g_holdPaused = false;
}

}  // namespace rt
