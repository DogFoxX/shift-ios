# The program: Shift, US disc with Title Update 3

Title ID `454108B4`, Media ID `1C48E402`. Image `82000000`, size `12B0000`, entry `826FFBF0`. `tools/tu3.py` writes it to
`out/private/tu3`. Slightly Mad Studios' engine (`MWL::SMS::...`): **no address or structure from ProStreet or Undercover holds here.**

`shift.toml` is the recompiler's settings; `.shift.gen.toml`, `code_pointers.txt` are made by `tools/recomp.py`, and the switch
tables (581) by `tools/find_switches.py`. `xenonrecomp.patch` is for XenonRecomp `ddd128b`.

A hook: `PPC_FUNC_IMPL(__imp__sub_X); PPC_FUNC(sub_X) {...}` in `src/runtime/`.

## System

| Address | What |
| --- | --- |
| `82700A00` `82700AF0` `82700BD0` `82700C30`, `8270F150` | fibers (`fibers.cpp`) |
| `82FEC9E0` | the main loop |
| `8265F590` | present |
| `823B0100`, `823AFBC0` | D3D Swap; what it puts into the command list (`frame_rate.cpp`). Device `+351C`: PresentationInterval |
| `823AFA10`, `823AF8F8` | swap callback, vblank |
| `823AB5C8` | one check of the wait for a fence (`waits.cpp`) |
| `822FA928` | the physics threads ("Controller"): ask for work with `Sleep(0)` in between |

## Screens

| Address | What |
| --- | --- |
| `83105AB8...` | table of the screens |
| `831D9D60` | the language splash, while it is there |
| `82383710` | `cmdSplatterMenuScreen` is made: the Start screen's last part (`startup.cpp`) |
| `82328C10` | `cmdFEDialogScreen` is made |
| `82332E80`, `823457E0` | the screens' base: made, destroyed |

## The race

| Address | What |
| --- | --- |
| `831D364C` | `CInGameSection*`: `+C` HUD, `+2CC` phase, `+13D0` paused, `+13D4` replay paused |
| `82F5D4B8` | its SetPaused |
| `82F92990` | the HUD's update, each frame. HUD `+D8`/`+E4`: count and list of its sheets (`driving.cpp`, PlaceSheets) |
| `82F7A690` | the turbo gauge's update; `r4` is the player's physics object |
| physics object | `+1C` velocity (3 floats, m/s), `+40` gear, `+44` revs, `+48` steering, `+6BC` nitrous kit, `+6C4` nitrous left |
| `83208C20` | the profile's options: `+8DC` 1 for km/h |
| `82664F68` | motion blur's pass |
| `826A41A8` | depth of field's pass (not hooked) |

Steering from the stick: `M * ((|x| - 0.25) / 0.75) ^ 1.65`. Default layout: RT accelerate, LT brake, RB/LB shift, A handbrake,
B nitrous, X view, Y look back, Back reset, Start pause, right stick free look.

## Drawing

Four shadow maps of 1024x1024 (pitch 1040); the mirror 512x256 (pitch 560); the scene in strips, 1280 wide; the exposure is one
pixel, `0EB71000`/`0EB72000`, each frame's made from the last. Foliage uses alpha to coverage. Most shaders come
from the disc's packed files and not the program (`tools/pipeline_list.py`).

## A new version of the program

Everything above has to be found again.
