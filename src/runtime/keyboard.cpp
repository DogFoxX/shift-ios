// The console's keyboard (XamShowKeyboardUI): the app shows a text field of its own over the game (touch_ui.h), and what is
// typed there is the answer. The desktop host has no such field: there it is cancelled at once.
#include <algorithm>
#include <mutex>

#include "rt.h"
#include "touch_ui.h"

namespace rt {
namespace {
std::mutex g_mu;
GameKeyboard g_keys;
uint32_t g_result = 0, g_overlapped = 0;

void Finish(const std::string* text) {
  std::lock_guard<std::mutex> l(g_mu);
  if (!g_keys.open) return;
  g_keys.open = false;
  if (text && g_result) {
    const uint32_t n = std::min<uint32_t>(uint32_t(text->size()), g_keys.longest);
    for (uint32_t i = 0; i < n; i++) St16(g_result + i * 2, uint8_t((*text)[i]));
    St16(g_result + n * 2, 0);
  }
  CompleteOverlapped(g_overlapped, text ? 0 : 1223);  // (ERROR_CANCELLED)
}
}  // namespace

GameKeyboard KeyboardState() {
  std::lock_guard<std::mutex> l(g_mu);
  return g_keys;
}
void KeyboardDone(const std::string& text) { Finish(&text); }
void KeyboardCancel() { Finish(nullptr); }

bool KeyboardOpen(uint32_t with, uint32_t result, uint32_t chars, uint32_t overlapped) {
#ifdef __APPLE__
  if (!overlapped || !result || chars < 2) return false;
  std::lock_guard<std::mutex> l(g_mu);
  if (g_keys.open) return false;
  g_keys.text.clear();
  for (uint32_t i = 0; with && i < 255; i++) {
    const uint16_t c = Ld16(with + i * 2);
    if (!c) break;
    if (c >= 32 && c < 127) g_keys.text += char(c);
  }
  g_keys.longest = chars - 1;
  g_keys.takes[0] = 0xFFFFFFFF00000000ull;                     // all that can be printed
  g_keys.takes[1] = 0x7FFFFFFFFFFFFFFFull;
  g_keys.open = true;
  g_keys.opened++;
  g_keys.asked++;  // (with a controller too: there is no other keyboard)
  g_result = result;
  g_overlapped = overlapped;
  St32(overlapped, 997);  // ERROR_IO_PENDING, until it is answered
  return true;
#else
  return false;
#endif
}

void KeyboardReset() {
  std::lock_guard<std::mutex> l(g_mu);
  g_keys.open = false;
}

}  // namespace rt
