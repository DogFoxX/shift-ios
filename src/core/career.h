// The career in the game's save (docs/SAVES.md): XML that names every value. Only read.
#pragma once
#include <cstdint>
#include <vector>

namespace ps {

struct Career {
  int64_t cash = -1;   // -1: not found
  int64_t stars = -1;  // -1: not found
};
// `file`: the whole save, save/<profile>/NFS SHIFT/NFS SHIFT. False if there is no career in it to read.
bool ReadCareer(const std::vector<uint8_t>& file, Career* out);

}  // namespace ps
