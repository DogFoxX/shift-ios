#pragma once
// Whether the game is played by touch. While driving: touch_drive.h.
//
#include <cstdint>
#include <string>

#include "input.h"

namespace rt {

// What the game reads from controller `user`: `pad` with the buttons that fingers press in the menus.
// Without any controller connected, the first tap connects one of its
// own, until a real one is there (xam.cpp).
PadState TouchPad(uint32_t user, const PadState& pad);
// Whether the game is played by touch: with that one, or with a controller connected but the screen tapped since its
// last button press.
bool PlayedByTouch();
void NoteTap();  // the screen was tapped
void NoteController(uint32_t user, const PadState& pad);  // a controller as it is, at each reading

// The console's on-screen keyboard, which the game asks for a text (keyboard.cpp). The app shows a text field over the game;
// what is typed there is the answer.
struct GameKeyboard {
  uint32_t opened = 0;  // counts the times it opened (0: never)
  uint32_t asked = 0;   // counts the times it is to be shown with a controller too
  bool open = false;
  std::string text;     // what was in its box when it opened (the game fills some in)
  uint32_t longest = 0;
  bool capitals = false;   // letters are made capitals
  uint64_t takes[2] = {};  // the ASCII characters it takes (a bit each)
  bool Takes(char c) const { return uint8_t(c) < 128 && (takes[uint8_t(c) >> 6] >> (uint8_t(c) & 63) & 1); }
};
GameKeyboard KeyboardState();  // any thread
void KeyboardDone(const std::string& text);
void KeyboardCancel();
// XamShowKeyboardUI: `with` is there to begin with (UTF-16), the answer goes to `result` (`chars` with its end), then
// `overlapped` is done. False: nobody can type here.
bool KeyboardOpen(uint32_t with, uint32_t result, uint32_t chars, uint32_t overlapped);
void CompleteOverlapped(uint32_t overlapped, uint32_t result);  // xam.cpp
void KeyboardReset();  // the session ended

// The session ended.
void TouchReset();

}  // namespace rt
