// The console's EDRAM read and written under more than one description. Here each target is a texture of its own, so
// what the game does this way has to be put on the one texture that is meant. Shared by the Metal renderer, the
// pipeline recorder and the desktop's CPU renderer, which can keep its targets apart the same way (PS_SOFT_SPLIT=1)
// and then shows what the phone shows. Shift does three such things:
//
//  - It draws in a format and copies, or goes on drawing, in another one of the same bits (TargetFormat).
//  - It clears a target at one sample a pixel as one of half the pitch with four, which the console does four times as
//    fast, and only what is right of the last whole tile as itself (EdramViews).
//  - It clears colour with the depth unit, twice as fast again: depth and stencil written over the colour's tiles.
#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <set>

#include "gpu.h"
#include "xenos.h"

namespace gpu {

// The format a target is known by: those with the same bits in EDRAM are one target. (The _AS_ formats differ in how
// exactly they are blended, the gamma one in what the numbers mean.)
constexpr uint32_t TargetFormat(uint32_t f) {
  switch (f) {
    case kColor_8_8_8_8_GAMMA: return kColor_8_8_8_8;
    case kColor_2_10_10_10_AS_10_10_10_10: return kColor_2_10_10_10;
    case kColor_2_10_10_10_FLOAT_AS_16_16_16_16: return kColor_2_10_10_10_FLOAT;
    default: return f;
  }
}

class EdramViews {
 public:
  // Colour that a draw clears with depth and stencil: (x0,y0)-(x1,y1) of the target `colourInfo` (as RB_COLOR_INFO has
  // it) at `pitch`, one sample a pixel, to these bits.
  struct ColourClear {
    uint32_t colourInfo = 0, pitch = 0, bits = 0;
    int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    explicit operator bool() const { return pitch != 0; }
  };

  // The registers to draw `d` with: its own, or a copy that puts a clear at half the pitch and four samples on the
  // target it is for. The copy holds until the next call.
  const RegisterFile* Of(const DrawCall& d, const Memory& mem, ColourClear& colour) {
    colour = {};
    const RegisterFile& r = *d.regs;
    const uint32_t mode = r[RB_MODECONTROL] & 7, si = r[RB_SURFACE_INFO], pitch = si & 0x3FFF;
    if ((mode != 4 && mode != 5) || ((si >> 16) & 3) != 2 || !pitch) return d.regs;
    // A clear's rectangle: one, in pixels, made by the CPU (position and colour, 7 numbers a corner).
    VertexFetch vf{};
    uint32_t fetches = 0;
    if (d.vs)
      for (uint32_t i = 0; i < 96; i++)
        if (d.vs->vertexFetchMask[i / 32] & (1u << (i % 32)))
          vf = {r[SHADER_CONSTANT_FETCH_00_0 + i * 2], r[SHADER_CONSTANT_FETCH_00_0 + i * 2 + 1]}, fetches++;
    const bool clear = d.prim() == PrimitiveType::kRectangleList && d.count() == 3 && (r[PA_CL_VTE_CNTL] & 0x3F) == 0 &&
                       fetches == 1 && vf.sizeDwords() == 21;
    const uint64_t place = uint64_t(r[RB_DEPTH_INFO] & 0xFFF) << 32 | uint64_t(r[RB_COLOR_INFO] & 0xFFF) << 16 | pitch;
    if (!clear) {
      // (Something is really drawn there with four samples. Not by a draw that writes nothing: the game's marks for the CPU
      // are such points, at whatever surface is set. One at a clear's left every clear after it on the wrong target: until
      // 0.1.5 the language and loading screens stayed on the picture.)
      if ((mode == 4 && r[RB_COLOR_MASK]) || (r[RB_DEPTHCONTROL] & 3)) real_.insert(place);
      return d.regs;
    }
    // (twice the widest picture's half: no target has more)
    if (pitch * 2 > 1280 || real_.count(place)) return d.regs;

    if (!copy_) copy_ = std::make_unique<RegisterFile>();
    *copy_ = r;
    uint32_t* v = copy_->v;
    v[RB_SURFACE_INFO] = (si & ~(0x3FFFu | 3u << 16)) | pitch * 2;
    // pixel = 2 * (position + half)
    const float half = (r[PA_SU_VTX_CNTL] & 1) ? 0.f : 0.5f;
    v[PA_CL_VTE_CNTL] |= 0xF;
    v[PA_CL_VPORT_XSCALE] = v[PA_CL_VPORT_YSCALE] = AsUint(2.f);
    v[PA_CL_VPORT_XOFFSET] = v[PA_CL_VPORT_YOFFSET] = AsUint(half);
    for (uint32_t reg : {uint32_t(PA_SC_WINDOW_SCISSOR_TL), uint32_t(PA_SC_WINDOW_SCISSOR_BR)}) {
      const uint32_t x = std::min((v[reg] & 0x3FFF) * 2, 8192u), y = std::min(((v[reg] >> 16) & 0x3FFF) * 2, 8192u);
      v[reg] = (v[reg] & ~0x3FFF3FFFu) | y << 16 | x;
    }
    const uint32_t wo = v[PA_SC_WINDOW_OFFSET];
    v[PA_SC_WINDOW_OFFSET] = ((wo & 0x3FFF) * 2 & 0x7FFF) | (((wo >> 16) & 0x3FFF) * 2 & 0x7FFF) << 16;

    // Depth and stencil, both always written, where the colour target is.
    const uint32_t di = r[RB_DEPTH_INFO], ci = r[RB_COLOR_INFO], dc = r[RB_DEPTHCONTROL];
    if (mode == 5 && (di & 0xFFF) == (ci & 0xFFF) && !IsColorFormat64bpp((ci >> 16) & 0xF) && (dc & 0x1C777) == 0x8777) {
      float p[21];
      for (uint32_t i = 0; i < 21; i++) p[i] = AsFloat(mem.Load32(vf.address() + i * 4, vf.endian()));
      auto edge = [&](int axis, bool far) {
        const float a = far ? std::max({p[axis], p[7 + axis], p[14 + axis]}) : std::min({p[axis], p[7 + axis], p[14 + axis]});
        return int32_t((a + half) * 2.f);
      };
      const float z = std::clamp(p[2], 0.f, 1.f);
      if (((di >> 16) & 1) == 0 || z == 0.f)  // (the float depth format: only 0 so far)
        colour = {ci, pitch * 2, uint32_t(double(z) * 16777215.0 + 0.5) << 8 | (r[RB_STENCILREFMASK] & 0xFF),
                  edge(0, false), edge(1, false), edge(0, true), edge(1, true)};
    }
    return copy_.get();
  }

 private:
  std::unique_ptr<RegisterFile> copy_;
  std::set<uint64_t> real_;
};

}  // namespace gpu
