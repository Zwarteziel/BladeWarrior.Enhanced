<img width="1280" height="960" alt="20261126222059_1" src="https://github.com/user-attachments/assets/6e10e586-bab7-4b5c-9bde-48202b50f688" />



# Blade Warrior Enhanced

(Version 1.3.2)

In 1991 Image Works and Mirrorsoft released [**Blade Warrior**](https://en.wikipedia.org/wiki/Blade_Warrior), a side-scrolling
action game that was praised for it's beautiful silhouette-style graphics.
While the Amiga-version featured moody colored backdrops, the PC-version only
used a single blue-colored backdrop that used the EGA-pallette. In addition,
the Amiga-version played some nice soundeffects while the PC-version used the
PC-speaker. Other noticable differences where the lack of a lightning and
thunder on the PC's side, and noticable slowdowns when the game scrolled large
sprites such as portals and castles in the background. Despite these failings,
I truly loved the game as a kid and wrote [a review](https://steamcommunity.com/id/zwarteziel/recommended/1140260) and [a guide](https://steamcommunity.com/sharedfiles/filedetails/?id=2207920987) several years ago.

Blade Warrior Enhanced enables you to play the MS-DOS verion of **Blade Warrior**,
on a modern Windows-installation without the need to install DOSBox. You need your
own copy of the original game, that can nowadays be bought on [GOG](https://www.gog.com/en/game/blade_warrior) or [Steam](https://store.steampowered.com/app/1140260/Blade_Warrior/). 
The original `BLADE.EXE` runs unchanged inside a small PC emulation layer made
for this one game. SDL3 handles the window, scaling, sound and gamepads.

## What's enhanced

_Graphics_
- The backdrop-colors of all paths match those of the Amiga version
- A lightning-effect is shown in the sky at intervals
- Sprites like the mandrake have been re-colored to match the Amiga version
- CRT-shaders from DOSBox Staging 0.83 add a correct look for VGA and EGA 

_Sounds_
- (optional) AdLib sounds have been added, in addition to the original PC-speaker sounds
- (optional) AdLib music has been added for the main menu; The original game had none. 

_Gameplay_
- A journal has been added, listing the hints you find and quotes from wizards
- The journal has a map that shows were you've been and which gates are open
- The game maintains a steady scrolling speed, preventing original slowdowns
- Lightning and thunder intensify as Murk draws near
- You can now play the game with a modern controller

_Settings menu_
- Ctrl+M opens a menu in the style of a DOS text screen with nearly all settings, each with a short explanation; the game waits while it is open. With a gamepad: press both sticks in. Its colours are those of the parchment menus of the game, and you can change each of them; ice blue, amber, green and white are there too.

All these changes can be turned on or off in the settings menu (Ctrl+M), in the .ini file or with hotkeys.

##

<img width="1280" height="960" alt="20261126224115_1" src="https://github.com/user-attachments/assets/bc04ce53-3efc-4265-9644-047a6da8625b" />


## Installation

1. Copy `BladeWarrior-Enhanced.exe` into the folder that holds `BLADE.EXE`
   and the `EGA` and `CGA` folders.
2. Start `BladeWarrior-Enhanced.exe`.

On first start the program writes `bladewar-enhanced.ini` next to the exe. All
settings are in that file, each with a short explanation. Most of them are also
in the settings menu (Ctrl+M).
Saved games (`*.gam`) are written to the game folder, as in the original.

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
| Ctrl+M | Settings menu; the game waits (gamepad: press both sticks in) |
| Alt+Enter or F11 | Full screen on/off |
| F12 | Screenshot (`bladewarNNNN.bmp`) |
| Ctrl+F11 / Ctrl+F12 | Slower / faster: frame rate -1 / +1 (saved in the ini file; with `frame_rate=0` the CPU speed, `mips`) |
| Ctrl+F9 | Speed, frame rate and CPU speed in the picture (they are always in the title bar) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F5 or Ctrl+F1 | EGA / VGA monitor (saved) |
| Ctrl+F4 | AdLib / PC speaker sound (saved) |
| Ctrl+F3 | Show in the title bar the path and place you are on, and where Murk is |
| M / I / Esc | On the map / inventory screen: back to the world (EGA and VGA) |
| I / M / J | On the map / inventory screen: straight to the inventory, map or journal |
| J | Journal: the scrolls you have found and the hints the wizards told you. Left/Right: page, S/H/M: scrolls/hints/map, J/Esc: close (EGA and VGA, in the world) |

## Default gamepad layout

A works as Ctrl: hold it and push the left stick for the four attacks, as on
the keyboard.

| Gamepad | Game |
|---|---|
| Left stick / d-pad | Cursor keys: walk, catch (up), pick up (down). Left stick on the menus, map, inventory, laboratory and trade screen: the mouse pointer |
| Y | Inventory (I); on the map: straight to the inventory, in the inventory: back to the world |
| X | Shoot (Space) |
| B | Map (M); on the menus, map, inventory, laboratory and trade screen: Esc |
| A | Ctrl: hold A and push the left stick for the attacks, as with Ctrl and the cursor keys (up overhead slash, left low slash, right high thrust, down low thrust); on the menus, map, inventory, laboratory and trade screen: mouse click |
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

Every button can be changed in the settings menu (Ctrl+M, tab Input), or in the `[gamepad]` and `[gamepad_layer]` sections
of the ini file.

## Building from source

The Windows build is cross-compiled on Linux with mingw-w64 and a static SDL3
3.4 (see `build.sh`). The emulator core is in `core/`, a copy of
[ZWZ.DOS.Enhanced.Core](https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core)
kept with `git subtree` (`git subtree pull --prefix=core
https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core.git main --squash`). The
game code is in `src/`: `game.c` (settings, keys, gamepad, the hooks into the
core), `sound.c`, `world.c`, `journal.c`, `music.c` and `menu.c` (the game's own
settings in the settings menu). `build.sh` also
builds `build/headless`, the core's test runner with this game, which runs
the game without a window from a script with key presses, mouse clicks and
screenshots.

## Licences

- Blade Warrior Enhanced source code and ZWZ.DOS.Enhanced.Core (`core/`):
  GPL-3.0-or-later, (c) 2026 Zwarteziel. See `LICENSE`.
- CRT shaders and image adjustments (`core/third_party/dosbox-staging-shaders`):
  MIT, (c) The DOSBox Staging Team, Hyllian, Tyrells and others. See the README
  in that folder.
- Nuked-OPL3 (`core/third_party/opl3.c`, `opl3.h`, plays the sound effects in
  AdLib mode and the music): LGPL-2.1-or-later, (c) Nuke.YKT.
- SDL3 (linked statically in the Windows build): zlib licence.
- Characters of the settings menu and the DOS text screen (`core/pc/text_fonts.inc`): from the Ultimate Oldschool PC Font Pack
  by VileR (https://int10h.org/oldschool-pc-fonts/), CC BY-SA 4.0, changed from outlines to bits.
  See `core/third_party/LICENSE.oldschool-pc-fonts`.
- 8x8 BIOS font: derived from font8x8 by Daniel Hepper (public domain).
- Icon: original pixel art made for this project, GPL-3.0-or-later.
- Blade Warrior is (c) Image Works / Mirrorsoft. No game files are included.

##

<img width="1280" height="960" alt="20261126224542_1" src="https://github.com/user-attachments/assets/1e72c395-af63-4b21-8c6e-61585085235d" />
