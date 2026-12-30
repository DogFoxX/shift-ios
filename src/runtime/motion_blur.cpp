// Motion Blur "Off" (Display tab): the game's own pass for it isn't drawn.
#include <atomic>
#include <cstdlib>

#include "boot.h"
#include "rt.h"

namespace {
std::atomic<bool> g_drawn{!getenv("PS_NO_MOTION_BLUR")};
}
namespace rt {
void SetMotionBlur(bool enabled) { g_drawn = enabled; }
}  // namespace rt

// Draws the race's view over itself, smeared along how each point moved since the last frame (MotionBlur3.fx).
PPC_FUNC_IMPL(__imp__sub_82664F68);
PPC_FUNC(sub_82664F68) {
  if (g_drawn) __imp__sub_82664F68(ctx, base);
}
