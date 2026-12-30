// What the ProStreet and Undercover ports do with hooks in their games' own routines, not done for Shift yet.
//
// Shift is another studio's engine: none of those addresses mean anything here, and a hook at a wrong one breaks the
// game. So the interfaces the app and the runtime use are kept, and each does nothing (the game runs as on the
// console) until its routine has been found in Shift. A feature that is ported gets its own file and leaves this one.
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>

#include "aspect.h"
#include "driving.h"
#include "game_speed.h"
#include "gyro.h"
#include "input.h"
#include "rt.h"
#include "shadow.h"
#include "startup.h"
#include "threads.h"
#include "touch_ui.h"

namespace rt {


void SetAspectFill(double) {}
bool AspectFrameDone() { return false; }
double AspectSqueeze() { return 1; }



void GameTicks(uint64_t* ticks, uint64_t* frames) { *ticks = *frames = 0; }
void QueryWaits(uint64_t* waits, uint64_t* ns) { *waits = *ns = 0; }

// The input lag timeline (game_speed.h).
void LatMark(char what) {
  using clock = std::chrono::steady_clock;
  static const double from = getenv("PS_LAT_LOG") ? atof(getenv("PS_LAT_LOG")) : -1;
  if (from < 0) return;
  static const clock::time_point t0 = clock::now();
  double t = std::chrono::duration<double>(clock::now() - t0).count();
  if (t < from || t > from + 3) return;
  PS_LOG("lat", "%c %.2f ms thread %zx", what, t * 1000, std::hash<std::thread::id>()(std::this_thread::get_id()) & 0xFFFF);
}

}  // namespace rt
