#pragma once
// Touch driving controls: what the fingers do on the app's own controls over the game
// (src/app/TouchDrive.mm) becomes the controls of the game's default controller layout, and the
// app gets what its speedometer shows. As in the ProStreet port, without a drag race's controls.
//
// They are there while the game is played without a controller or the screen was tapped since its last
// button (rt::PlayedByTouch, touch_ui.h). Then the game's own gear, speed, driving aids and nitrous are left out of
// its HUD, and its map is higher, above the steering (driving.cpp).
#include <cstdint>

#include "input.h"

namespace rt {

enum TouchControl : uint32_t {
  kTouchGas = 1, kTouchBrake = 2, kTouchHandbrake = 4, kTouchNitrous = 8, kTouchLookBack = 16,
  kTouchView = 128, kTouchReset = 256, kTouchPause = 512,
};

// What is held now (TouchControl bits) and the steering (-1 left .. 1 right). Any thread. A
// control let go at once is still held long enough for the game to see it.
void SetTouchDrive(uint32_t held, float steer);

// Adds the touch controls to controller 0 while the car is driven. Game threads (xam.cpp).
void TouchDrive(uint32_t user, PadState* pad);

// The gauges of the player's car, as the game's own HUD has them.
struct DriveGauges {
  bool controls = false;  // the car is driven by touch and its HUD is up
  bool speedo = false;    // the game would show its speedometer
  bool kmh = true;
  float speed = 0;        // in km/h or mph
  int gear = 1;           // 0 R, 1 N, 2 first ...
  bool hasNitrous = false;  // the car has a kit
  float nitrous = 0;      // how much is left, 0 .. 1
};
DriveGauges TouchGauges();  // any thread
void SetTouchGauges(const DriveGauges& g);  // each frame of a race (driving.cpp)

void TouchDriveReset();  // the session ended

}  // namespace rt
