#include "career.h"

#include <cstdlib>
#include <string_view>

namespace ps {
namespace {

// The value of `<prop name="..." data="N"` from `at` on; -1 if there is none.
int64_t Number(std::string_view xml, std::string_view prop, size_t* at) {
  const size_t i = xml.find(prop, *at);
  if (i == std::string_view::npos) return -1;
  *at = i + prop.size();
  int64_t n = 0;
  size_t digits = 0;
  for (size_t c = *at; c < xml.size() && xml[c] >= '0' && xml[c] <= '9' && digits < 18; c++, digits++) n = n * 10 + (xml[c] - '0');
  return digits ? n : -1;
}

}  // namespace

// The save is "MC02", its sizes and checksums, then <Reflection>: what each class
// has, and <data class="GamerProfile">: the profile itself.
bool ReadCareer(const std::vector<uint8_t>& file, Career* out) {
  *out = {};
  std::string_view xml(reinterpret_cast<const char*>(file.data()), file.size());
  if (xml.substr(0, 4) != "MC02") return false;
  const size_t from = xml.find("<data class=\"GamerProfile\"");
  if (from == std::string_view::npos) return false;
  const size_t end = xml.find("</Reflection>", from);
  xml = xml.substr(from, end == std::string_view::npos ? end : end - from);

  size_t at = 0;
  out->cash = Number(xml, "<prop name=\"Career Prize Money\" data=\"", &at);

  // The stars won: each race's best, of the player (the other drivers' are after them).
  const size_t player = xml.find("<prop name=\"Player\">");
  if (player != std::string_view::npos) {
    const size_t others = xml.find("<prop name=\"NPC\"", player);
    const std::string_view mine = xml.substr(player, others == std::string_view::npos ? others : others - player);
    out->stars = 0;
    for (size_t s = 0;;) {
      const size_t before = s;
      const int64_t n = Number(mine, "<prop name=\"Stars\" data=\"", &s);
      if (s == before) break;
      if (n > 0) out->stars += n;
    }
  }
  return out->cash >= 0;
}

}  // namespace ps
