// Touch driving controls (touch_drive.h).
#include "touch_drive.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

#include "gyro.h"
#include "rt.h"
#include "touch_ui.h"

using namespace rt;
using Clock = std::chrono::steady_clock;

namespace {
std::atomic<uint32_t> g_held{0}, g_latched{0}, g_reads{0};
std::atomic<int64_t> g_pressedAt{0};
std::atomic<float> g_steer{0};

std::mutex g_mu;
DriveGauges g_gauges;
Clock::time_point g_gaugesAt;
#ifndef __APPLE__
// Desktop tests: PS_TOUCH_DRIVE="<seconds>:<held, TouchControl bits>:<steer>,..." from then on, counted from the first
// reading.
void Scripted() {
  struct Step {
    double t;
    uint32_t held;
    float steer;
  };
  static std::vector<Step> steps = [] {
    std::vector<Step> v;
    for (const char* s = getenv("PS_TOUCH_DRIVE"); s && *s;) {
      Step e{};
      if (sscanf(s, "%lf:%u:%f", &e.t, &e.held, &e.steer) == 3) v.push_back(e);
      s = strchr(s, ',');
      if (s) s++;
    }
    return v;
  }();
  static const Clock::time_point t0 = Clock::now();
  const double now = std::chrono::duration<double>(Clock::now() - t0).count();
  while (!steps.empty() && now >= steps.front().t) {
    PS_LOG("touch", "scripted: held %u, steer %.2f", steps.front().held, double(steps.front().steer));
    SetTouchDrive(steps.front().held, steps.front().steer);
    steps.erase(steps.begin());
  }
}
#endif
}  // namespace

namespace rt {

void SetTouchDrive(uint32_t held, float steer) {
  g_steer = std::isfinite(steer) ? std::clamp(steer, -1.f, 1.f) : 0.f;
  const uint32_t before = g_held.exchange(held);
  if (const uint32_t pressed = held & ~before) {
    g_reads = 0;
    g_pressedAt = Clock::now().time_since_epoch().count();
    g_latched |= pressed;
  }
}

void TouchDrive(uint32_t user, PadState* pad) {
#ifndef __APPLE__
  if (user == 0) Scripted();
#endif
  if (user != 0 || !pad->connected || !PlayedByTouch()) return;
  if (!Driving()) {
    g_latched = 0;
    return;
  }
  const uint32_t now = g_held.load() | g_latched.load();
  if (g_latched.load()) {
    const auto held = Clock::duration(Clock::now().time_since_epoch().count() - g_pressedAt.load());
    if (++g_reads >= 4 && held > std::chrono::milliseconds(70)) g_latched = 0;
  }
  if (now & kTouchGas) pad->rightTrigger = 255;
  if (now & kTouchBrake) pad->leftTrigger = 255;
  if (now & kTouchHandbrake) pad->buttons |= kPadA;
  if (now & kTouchNitrous) pad->buttons |= kPadB;
  if (now & kTouchView) pad->buttons |= kPadX;
  if (now & kTouchLookBack) pad->buttons |= kPadY;
  if (now & kTouchReset) pad->buttons |= kPadBack;
  if (now & kTouchPause) pad->buttons |= kPadStart;
  const float lx = float(pad->lx) / 32767.f + g_steer.load();
  pad->lx = int16_t(std::lround(std::clamp(lx, -1.f, 1.f) * 32767.f));
}

DriveGauges TouchGauges() {
  std::lock_guard<std::mutex> l(g_mu);
  DriveGauges g = g_gauges;
  // (no HUD any more: the race was left)
  if (Clock::now() - g_gaugesAt > std::chrono::milliseconds(500) || !Driving() || !PlayedByTouch()) g.controls = g.speedo = false;
  return g;
}

void SetTouchGauges(const DriveGauges& g) {
  std::lock_guard<std::mutex> l(g_mu);
  g_gauges = g;
  g_gaugesAt = Clock::now();
}

void TouchDriveReset() {
  g_held = g_latched = 0;
  g_steer = 0;
  std::lock_guard<std::mutex> l(g_mu);
  g_gauges = {};
}

}  // namespace rt
