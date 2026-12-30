// Waits that the game makes by checking over and over (on the console each such thread has a core to itself): here they
// sleep between checks, or until what they wait for has happened. PS_SPIN=1: as on the console.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <thread>

#include "rt.h"
#include "threads.h"

namespace {
using Clock = std::chrono::steady_clock;

bool Spin() {
  static const bool spin = getenv("PS_SPIN") != nullptr;
  return spin;
}

// One check of a wait loop has failed `n` times in a row: pause before the next. Spins first (the wait is often over
// within microseconds), then gives the core away, then sleeps in short steps.
void BackOff(uint32_t n) {
  if (n < 64) return;
  if (n < 128) std::this_thread::yield();
  else std::this_thread::sleep_for(std::chrono::microseconds(100));
}
}  // namespace

// Sleep(0): the physics threads ("Core 1/2: Controller", 822FA928) ask for work, and with none give the core away for a
// moment, round and round. A thread that does nothing else for a while sleeps a little each time.
void rt::YieldOrRest() {
  thread_local uint32_t idle = 0;
  thread_local Clock::time_point last;
  const Clock::time_point now = Clock::now();
  idle = now - last < std::chrono::microseconds(40) ? idle + 1 : 0;  // (longer: it had something to do)
  if (Spin() || idle < 24) {
    std::this_thread::yield();
    last = Clock::now();
    return;
  }
  std::this_thread::sleep_for(std::chrono::microseconds(150));
  last = Clock::now();
}

// D3D's wait for a fence: called once per check while the GPU has not reached it (a short delay, then the check for a hung
// GPU: 5 s without progress); it returns 1 to keep waiting. From 823BE758 it is a fence that the GPU stores: it sleeps until
// that has landed, and checks every 32 ms regardless.
PPC_FUNC_IMPL(__imp__sub_823AB5C8);
PPC_FUNC(sub_823AB5C8) {
  const bool fence = uint32_t(ctx.lr) == 0x823BE818;
  __imp__sub_823AB5C8(ctx, base);
  if (Spin() || ctx.r3.u32 == 0) return;
  thread_local uint32_t n = 0;
  thread_local Clock::time_point last;
  if (Clock::now() - last > std::chrono::milliseconds(2)) n = 0;
  if (fence && n >= 16) {
    // The caller's own test (823BE820): r31 its device, r30 the fence. Passed once it is no further behind the last one
    // issued (+2A9C) than the GPU's is.
    const uint32_t device = ctx.r31.u32, want = ctx.r30.u32, at = PPC_LOAD_U32(device + 0x2A90);
    const std::function<bool(uint32_t)> reached = [base, device, want](uint32_t gpu) {
      const uint32_t issued = PPC_LOAD_U32(device + 0x2A9C);
      return issued - want >= issued - gpu;
    };
    const std::function<bool()> passed = [&] { return reached(PPC_LOAD_U32(at)); };
    if (rt::Stopping()) rt::Park();  // (never left inside the wait's lock)
    if (!rt::WaitGpuEvent(passed, std::chrono::milliseconds(32), at, reached))
      rt::g_timedChecks[rt::kCheckFence].fetch_add(1, std::memory_order_relaxed);
  } else if (!fence) {
    if (n == 16) rt::GpuFlushWanted();  // (the renderer may hold the fence: Renderer::Signal)
    BackOff(n);
  }
  n++;
  last = Clock::now();
}
