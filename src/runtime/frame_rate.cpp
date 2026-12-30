// Frame Rate Limit above 30: the game asks D3D for a new picture every second refresh of a 60 Hz screen
// (PresentationInterval, the device's +351C). For more, the swap goes out at once, and the runtime's own pace (PaceSwap)
// sets the rate. The game's time and its physics go by the clock, not by pictures.
#include "gpu.h"
#include "rt.h"

// What D3D puts into the command list for a swap at the next interval (r3: the device).
PPC_FUNC_IMPL(__imp__sub_823AFBC0);
PPC_FUNC(sub_823AFBC0) {
  constexpr uint32_t kInterval = 0x351C, kAtOnce = 0x80000000;
  const uint32_t device = ctx.r3.u32, was = PPC_LOAD_U32(device + kInterval);
  const bool more = rt::GpuFrameRate() > 30;
  if (more) PPC_STORE_U32(device + kInterval, kAtOnce);
  __imp__sub_823AFBC0(ctx, base);
  if (more) PPC_STORE_U32(device + kInterval, was);
}
