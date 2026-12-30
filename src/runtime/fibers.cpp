// The 360 library's fibers (CreateFiber, SwitchToFiber), which the game's task scheduler uses (82407760 and on).
//
// Its SwitchToFiber saves the registers in the old fiber and loads the new one's, the stack pointer with them. The
// recompiled code also has frames on the host's stack, so here each guest fiber gets a host stack of its own, and a
// switch changes both. The registers need no saving in the guest's fiber: they stay in a copy on the stack left behind.
//
// A guest fiber: +0 parameter, +4 stack's top, +8 its limit, +0xC its allocation, +0x1C where it goes on, +0x30 r1,
// +0x120 r31 (a new one's routine). The running one is at KTHREAD +0x164.
#include <map>
#include <mutex>

#include "rt.h"
#include "threads.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

namespace {
using namespace rt;

constexpr uint32_t kFiberStart = 0x8270F140;  // where a new fiber goes on: calls r31, then ends the thread
constexpr uint32_t kNotNew = 0;               // put there once it has begun
constexpr size_t kStack = 2u << 20;           // only what is touched takes memory

struct HostFiber {
  uint32_t guest = 0;
  uint32_t thread = 0;  // the guest thread it runs on
#ifdef _WIN32
  void* handle = nullptr;
#else
  void* sp = nullptr;
  void* stack = nullptr;
#endif
  bool own = false;  // has a stack made here (not a thread's own)
};

std::mutex g_mu;
std::map<uint32_t, HostFiber*> g_fibers;  // by the guest's address
uint64_t g_session = 0;

HostFiber* Find(uint32_t guest) {
  std::lock_guard<std::mutex> l(g_mu);
  if (g_session != SessionId()) {  // the last session's: its threads are parked on those stacks for good
    g_fibers.clear();
    g_session = SessionId();
  }
  HostFiber*& f = g_fibers[guest];
  if (!f) {
    f = new HostFiber();
    f->guest = guest;
  }
  return f;
}

void FreeStack(HostFiber* f) {
  if (!f->own) return;
#ifdef _WIN32
  if (f->handle) DeleteFiber(f->handle);
  f->handle = nullptr;
#else
  if (f->stack) munmap(f->stack, kStack);
  f->stack = f->sp = nullptr;
#endif
  f->own = false;
}

// A new fiber's first and only routine.
[[noreturn]] void Begin() {
  PPCContext& ctx = CurrentContext();
  PPCFunc* start = LookupFunction(kFiberStart);
  start(ctx, g_base);
  PS_LOG("rt", "a fiber's routine returned");
  for (;;) Park();
}

#ifdef _WIN32
void WINAPI Entry(void*) { Begin(); }
void Prepare(HostFiber* f) { f->handle = CreateFiberEx(64 << 10, kStack, 0, Entry, nullptr); }
void Switch(HostFiber* from, HostFiber* to) {
  if (!IsThreadAFiber()) ConvertThreadToFiberEx(nullptr, 0);
  from->handle = GetCurrentFiber();
  SwitchToFiber(to->handle);
}
#else
#ifdef __APPLE__
#define FIBER_SYMBOL "_ps_fiber_switch"
#else
#define FIBER_SYMBOL "ps_fiber_switch"
#endif
extern "C" void ps_fiber_switch(void** from, void* to);
// What a call keeps on arm64 (AAPCS64): x19-x30, d8-d15, and the floating point mode.
__asm__(
    ".text\n.p2align 2\n.globl " FIBER_SYMBOL "\n" FIBER_SYMBOL ":\n"
    "  sub sp, sp, #176\n"
    "  stp x19, x20, [sp, #0]\n  stp x21, x22, [sp, #16]\n  stp x23, x24, [sp, #32]\n"
    "  stp x25, x26, [sp, #48]\n  stp x27, x28, [sp, #64]\n  stp x29, x30, [sp, #80]\n"
    "  stp d8, d9, [sp, #96]\n  stp d10, d11, [sp, #112]\n  stp d12, d13, [sp, #128]\n  stp d14, d15, [sp, #144]\n"
    "  mrs x9, fpcr\n  str x9, [sp, #160]\n"
    "  mov x9, sp\n  str x9, [x0]\n  mov sp, x1\n"
    "  ldr x9, [sp, #160]\n  msr fpcr, x9\n"
    "  ldp x19, x20, [sp, #0]\n  ldp x21, x22, [sp, #16]\n  ldp x23, x24, [sp, #32]\n"
    "  ldp x25, x26, [sp, #48]\n  ldp x27, x28, [sp, #64]\n  ldp x29, x30, [sp, #80]\n"
    "  ldp d8, d9, [sp, #96]\n  ldp d10, d11, [sp, #112]\n  ldp d12, d13, [sp, #128]\n  ldp d14, d15, [sp, #144]\n"
    "  add sp, sp, #176\n  ret\n");
void Prepare(HostFiber* f) {
  f->stack = mmap(nullptr, kStack, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (f->stack == MAP_FAILED) {
    f->stack = nullptr;
    return;
  }
  mprotect(f->stack, 16384, PROT_NONE);  // (running over the end stops there)
  uint64_t* frame = reinterpret_cast<uint64_t*>(static_cast<char*>(f->stack) + kStack - 176);
  memset(frame, 0, 176);
  frame[11] = reinterpret_cast<uint64_t>(&Begin);  // x30
  f->sp = frame;
}
void Switch(HostFiber* from, HostFiber* to) { ps_fiber_switch(&from->sp, to->sp); }
#endif

// In a function of its own: a recompiled routine's ctx is __restrict, so there the compiler drops the registers written
// for the new fiber, as nothing it can see reads them before they are written again.
__attribute__((noinline)) void SwitchGuest(PPCContext& ctx) {
  const uint32_t kthread = Ld32(ctx.r13.u32 + 0x100), now = Ld32(kthread + 0x164), next = ctx.r3.u32;
  if (Stopping()) Park();
  if (now == next) return;
  HostFiber* from = Find(now);
  HostFiber* to = Find(next);
  const bool fresh = Ld32(next + 0x1C) == kFiberStart;
  if (fresh) {
    FreeStack(to);  // (one deleted, and a new one in the same place)
    Prepare(to);
    to->own = true;
    to->thread = kthread;
    St32(next + 0x1C, kNotNew);
  } else if (to->thread != kthread) {
    PS_LOG("rt", "fiber %08X of thread %08X is switched to on %08X", next, to->thread, kthread);
  }
  from->thread = kthread;

  const PPCContext kept = ctx;
  St32(now + 0x1C, kNotNew);
  St64(now + 0x30, ctx.r1.u64);
  St32(kthread + 0x164, next);
  St32(kthread + 0xD0, Ld32(next + 4));  // KeSetCurrentStackPointers: the stack's allocation, top and limit
  St32(kthread + 0x5C, Ld32(next + 4));
  St32(kthread + 0x60, Ld32(next + 8));
  St32(ctx.r13.u32 + 0x70, Ld32(next + 4));
  St32(ctx.r13.u32 + 0x74, Ld32(next + 8));
  if (fresh) {
    ctx.r1.u64 = Ld64(next + 0x30);
    ctx.r31.u64 = Ld64(next + 0x120);
  }
  Switch(from, to);
  ctx = kept;
  ctx.fpscr.setcsr(ctx.fpscr.csr);
}
}  // namespace

// SwitchToFiber(fiber).
PPC_FUNC(sub_82700C30) { SwitchGuest(ctx); }

// DeleteFiber(fiber): its host stack goes too, unless it is the one that runs (that ends the thread).
PPC_FUNC_IMPL(__imp__sub_82700BD0);
PPC_FUNC(sub_82700BD0) {
  const uint32_t fiber = ctx.r3.u32;
  if (fiber && Ld32(Ld32(ctx.r13.u32 + 0x100) + 0x164) != fiber) {
    HostFiber* f = Find(fiber);
    FreeStack(f);
    std::lock_guard<std::mutex> l(g_mu);
    g_fibers.erase(fiber);
    delete f;
  }
  __imp__sub_82700BD0(ctx, base);
}
