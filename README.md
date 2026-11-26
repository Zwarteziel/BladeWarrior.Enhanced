<img width="1280" height="960" alt="20261126222059_1" src="https://github.com/user-attachments/assets/6e10e586-bab7-4b5c-9bde-48202b50f688" />



# Blade Warrior Enhanced

(Version 1.0.0)

Blade Warrior Enhanced enables you to play the MS-DOS verion of **Blade Warrior**,
a side-scrolling action adventure from 1991 by Image Works / Mirrorsoft on modern
Windows without installing DOSBox. You need your own copy of the original game, 
that can nowadays be bought on GOG or Steam. 

The original `BLADE.EXE` runs unchanged inside a small PC emulation layer made
for this one game. The layer (x86 CPU, DOS, BIOS, CGA, EGA, VGA, PC speaker and
mouse) comes from SWOTL Enhanced. SDL3 handles the window, scaling, sound and
gamepads.

## What works

- The whole start-up: the adapter menu (CGA, EGA, VGA), the Image Works
  logo, the title screen, the main menu and the game itself. By default the
  game starts in VGA without the adapter menu (`adapter=` in the ini: vga,
  ega, cga or menu).
- **VGA colours.** With VGA (the default) the title screen has the
  softer VGA colours, as on a real VGA card. In the game itself EGA and VGA look
  the same, as in the original.
- **CRT shader.** The CRT shaders of DOSBox Staging 0.83. With
  `monitor=auto` the picture looks like a VGA monitor (double scanned) when you
  choose VGA, and like an EGA/CGA monitor (one line per scanline) otherwise.
- **Steady speed.** Blade Warrior moves everything a fixed step per frame,
  so on the slow PCs of 1991 the game slowed down whenever the screen was
  busy. With Speed = Fast in its Options menu it shows one frame per refresh
  of the monitor (Medium: every second refresh, Slow: every third).
  Blade Warrior Enhanced gives the emulated monitor the refresh rate you set
  in `frame_rate` (default 27; 25 is about the average speed of a 286 and
  close to the Amiga version) and runs the emulated PC fast enough for every
  frame. The game then runs at a steady 27 frames per second, without
  slowdowns.
  20 is about the average of a turbo XT; 70 the speed on a fast VGA PC.
  `frame_rate=0` gives the original behaviour, with the speed set by
  `cycles`, as in DOSBox. While the game waits for the next frame, the
  emulator sleeps, so it uses little of your PC.
- **Lightning, as in the Amiga version.** While you walk outside, one of the
  sky colours flashes white in short bursts, as on the Amiga (measured from a
  recording: flashes of 40 - 70 ms in bursts of 2 to 4). The pause between
  bursts is set with `lightning_pause` (default 6-20 seconds). As on the
  Amiga, the storm grows when Murk comes near: Blade Warrior Enhanced reads
  where the knight and Murk are on the paths of the world and counts the
  steps between them (`lightning_murk`). `lightning=off` switches it off.
- **Colours per area, as in the Amiga version.** With VGA, the night sky gets the colours of the Amiga version: grey-blue,
  sepia, grey-green or red, chosen by the path of the world you walk on
  (`area_palettes`, one per path). Going through a gate onto another path
  blends into the new colours in half a second. EGA and CGA keep their own
  colours; `area_colours=off` keeps the original blues in VGA too.
- **Start-up at the old speed.** The adapter menu, the Image Works logo and
  the title screen run at the speed of an old PC (`intro_cycles`, default
  1200, as in DOSBox) with a normal 70 Hz monitor, until the main menu
  appears. Esc (or Start on the gamepad) switches to full speed.
- **Mouse.** The Windows mouse moves the game's own pointer in the menus, the
  map, the laboratory and when trading. No capturing needed.
- **Gamepad.** See below.
- **One click, one action.** The original acts on every frame in which the
  mouse button is down, so on a fast PC one click could change an option
  several times. Now a click does one thing, however long you hold it
  (`click_once=0` in the ini file gives the original behaviour).
- **AdLib sound.** The sound effects were made for the PC speaker: a series
  of tones, a new one every 55 ms. Blade Warrior Enhanced plays every tone on
  an emulated AdLib card (Nuked-OPL3) with a softer FM instrument, each new
  tone with its own attack and the previous one ringing out. `instrument=`
  chooses the instrument: clarinet (default), flute, organ or marimba.
  `sound=pcspeaker`
  gives the original PC speaker; Ctrl+F4 switches while playing.
  With AdLib there are also new effects after the Amiga version: a swish for
  every sword swing (silent in DOS) and a struck-metal sound when you hit an
  enemy or an enemy hits you, instead of the short tunes (`effects=off`
  leaves them out), and thunder after the lightning (`thunder=`).

## Installation

1. Copy `BladeWarrior-Enhanced.exe` into the folder that holds `BLADE.EXE`
   and the `EGA` and `CGA` folders.
2. Start `BladeWarrior-Enhanced.exe`.

On first start the program writes `bladewar-enhanced.ini` next to the exe. All
settings are in that file, each with a short explanation. Saved games
(`*.gam`) are written to the game folder, as in the original.

## Keys

All keys of the original work (see the manual):

| Key | Action |
|---|---|
| Cursor left / right | Walk |
| Cursor up / down | Catch / pick up |
| Ctrl + Up | Overhead slash |
| Ctrl + Left | Low slash |
| Ctrl + Right | High thrust |
| Ctrl + Down | Low thrust |
| PgUp | Enter gate / tower |
| Space | Shoot (dragon flight) |
| F1 - F10 | Cast the spell in that slot |
| M / I | Map / inventory |
| Esc | Main menu |

Added by Blade Warrior Enhanced:

| Key | Action |
|---|---|
| Alt+Enter or F11 | Full screen on/off |
| F12 | Screenshot (`bladeNNNN.bmp`) |
| Ctrl+F11 / Ctrl+F12 | Slower / faster: frame rate -1 / +1 (saved in the ini file; with `frame_rate=0` the cycles) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F5 | EGA / VGA monitor (saved) |
| Ctrl+F4 | AdLib / PC speaker sound (saved) |
| Ctrl+F3 | Show in the title bar the path and place you are on, and where Murk is |
| M / I / Esc | On the map / inventory screen: back to the world (EGA and VGA) |
| I / M / J | On the map / inventory screen: straight to the inventory, map or journal |
| J | Journal: the scrolls you have found and the hints the wizards told you. Left/Right: page, S/H/M: scrolls/hints/map, J/Esc: close (EGA and VGA, in the world) |

## Default gamepad layout

The four attacks are on the face buttons, laid out like the cursor keys they
are made with.

| Gamepad | Game |
|---|---|
| Left stick / d-pad | Cursor keys: walk, catch (up), pick up (down); in menus: move the pointer |
| Y | Overhead slash (Ctrl+Up) |
| X | Low slash (Ctrl+Left) |
| B | High thrust (Ctrl+Right); on the menus, map, inventory, laboratory and trade screen: Esc |
| A | Low thrust (Ctrl+Down) |
| RT | Shoot (Space) |
| LT | Enter gate / tower (PgUp) |
| RB | Enter (choose in menus) |
| Start | Esc (main menu) |
| Back / View | Map (M) |
| Left stick click | Inventory (I) |
| Right stick | Mouse pointer; right stick click = mouse click |
| **LB held** + Y / X / B / A | Spells F1 / F2 / F3 / F4 |
| **LB held** + d-pad up / left / right / down | Spells F5 / F6 / F7 / F8 |
| **LB held** + RB / RT | Spells F9 / F10 |

Every button can be changed in the `[gamepad]` and `[gamepad_layer]` sections
of the ini file.

## Changes

- **1.0.0** - First public release

## Building from source

The Windows build is cross-compiled on Linux with mingw-w64 and a static SDL3
3.2 (see `build.sh`). `tools/headless.c` runs the game without a window from a
script with key presses, mouse clicks and screenshots, for tests.

## Licences

- Blade Warrior Enhanced source code, including the emulation layer of SWOTL
  Enhanced: GPL-3.0-or-later, (c) 2026 Zwarteziel. See `LICENSE`.
- CRT shaders and image adjustments (`third_party/dosbox-staging-shaders`): MIT,
  (c) The DOSBox Staging Team, Hyllian, Tyrells and others. See the README in
  that folder.
- Nuked-OPL3 (`third_party/opl3.c`, `opl3.h`, plays the sound effects in
  AdLib mode): LGPL-2.1-or-later, (c) Nuke.YKT.
- SDL3 (linked statically in the Windows build): zlib licence.
- 8x8 BIOS font: derived from font8x8 by Daniel Hepper (public domain).
- Icon: original pixel art made for this project, GPL-3.0-or-later.
- Blade Warrior is (c) Image Works / Mirrorsoft. No game files are included.

##

<img width="1280" height="960" alt="20261126224542_1" src="https://github.com/user-attachments/assets/1e72c395-af63-4b21-8c6e-61585085235d" />
