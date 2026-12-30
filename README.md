<p align="center">
  <img src="assets/hero.png" alt="Shift for iOS" width="640">
</p>

<h3 align="center">NFS Shift Xbox 360 recompiled to run natively on iOS</h3>

> [!NOTE]
> This project was built with the help of [Claude Code](https://claude.com/claude-code).

> [!IMPORTANT]
> **Bring your own files.** This project does not redistribute any game files: no ISO, no title
> updates and no DLC. You provide them yourself, from your own copy of the game.

## About

This project uses [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) to recompile the
game's Xbox 360 code into C++, ahead of time. Everything that runs that code on iOS is the
project's own custom runtime: the stand-in for the console's operating system, the Metal
renderer for its graphics chip, the audio, and the iOS app around it. It is the runtime of the
[ProStreet port](https://github.com/DogFoxX/prostreet-ios), fitted to Shift.
[docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md) explains how it fits together.

## Status

The game runs on the desktop test host up to and in the career's
first race. On an iPhone 17 the career's first two races have been played, at up to
24 fps with some hitches. What was slow has been changed since, but **that hasn't been tried on a device yet**.

## Running the game

You need an iPhone or iPad on iOS 18 or newer, your own US Xbox 360 copy of Need for Speed
Shift as an `.iso`, with Title Update 3, and a controller: the game's menus can't be used by touch yet.

1. **Build the IPA** ([below](#building-your-own-ipa)): `builds/Shift-<version>.ipa`.
2. **Sideload it.** The IPA is unsigned: install it with the signing app of your choice.
3. **Create a profile.** Open the app and tap **New Profile** on the home screen, or **Import**
   to bring in profiles exported from the app before. Each profile is its own player, with its own
   career, like a profile on the console.
4. **Add the game files.** Either way works:
   - **In the Files app:** open **On My iPhone → Shift** and put the files there: the
     `.iso`, `TU3.zip` (or the US disc's title-update package) and, if you have any, DLC in a
     `DLC` folder. They are found when the app opens.
   - **From the launcher:** open **Settings → System** and use **Choose ISO from Files**,
     **Choose TU3 from Files** and **Choose DLC from Files** (DLC as `.zip` files).

   The ISO must be the US disc (Title ID `454108B4`, Media ID `1C48E402`). Title Update 3 is
   required. Three DLC packs are supported: Exotics Racing Series, Ferrari Racing Series and
   Team Racing.
5. **Play.** The System tab shows what was found. Tap **Play** on the home screen.

## Features

**Graphics**
- Render Scale from 25% to 200% of the console's 1280x720
- Anti-Aliasing: FXAA, SMAA, TAA, MSAA 2x (the game's) or 4x, Bilinear, or off
- MetalFX Upscaling, with five upscaling targets
- Anisotropic Filtering and Extended Mipmaps
- Mirror Quality
- Shadow Quality, from off to Ultra
- Motion Blur on or off
- Frame Rate Limit of 30, 48, 60, 80 or 120 fps (48, 80 and 120 need a 120 Hz screen), with Match
  Screen Refresh Rate, Triple Buffer and Hold frames when late
- An FPS counter and a performance overlay
- An in-game menu that changes most of these while you play

**Performance**: Optimized, Balanced or High Performance presets, or Custom: the GPU thread on the
power-saving cores, and frame rate limits when the phone is warm or the battery is low.

**Controls**
- Controllers, with rumble, stick deadzones and remappable driving controls. The launcher can be
  used with a controller too, and shows Xbox or PlayStation icons to match it.
- Touch driving controls, with their own speedometer: steering as buttons or analogue, adjustable
  positions, sizes and opacity, and phone vibration.
- Gyro steering: steer by turning the phone, with an adjustable maximum rotation and deadzone, and
  an overlay that shows how far you steer.

Touch driving controls and remapped controls need the game's own controller layout left at its default.

**Also:** skip the startup videos, the Start screen and the career videos, profiles with play
history that can be exported and imported, saves and game and control settings kept per
profile, and a log with levels.

**Not there yet:** touch in the game's menus, cheats, mods, and an aspect ratio other than 16:9.

## Building your own IPA

The IPA is built on Windows, without a Mac, from your own copy of the game. Follow the build guide
in [docs/BUILD.md](docs/BUILD.md).

## Credits

Thanks to [XenonRecomp](https://github.com/hedge-dev/XenonRecomp), which recompiles the game's
code, and to [FFmpeg](https://ffmpeg.org/), whose XMA decoder plays its audio.

## License

GPLv3: see [LICENSE](LICENSE). Need for Speed Shift is a trademark of Electronic Arts. This
project is not affiliated with or endorsed by Electronic Arts.
