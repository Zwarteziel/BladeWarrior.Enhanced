# Blade Warrior Enhanced

Version 1.0.0

Play **Blade Warrior** (Image Works / Mirrorsoft, 1991), the MS-DOS version,
on modern Windows without installing DOSBox. You need your own copy of the
original game files.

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

- **1.0.0** - First public release: everything of 0.9.8.
- **0.9.8** - The blue inventory sparkles of 0.9.7 are gone again (parts of
  the visor and the flames briefly turned blue too).
- **0.9.7** - `amiga_sprites=on`: the sparkles on the knight's shield and
  sword in the inventory are blue, as on the Amiga.
- **0.9.6** - `amiga_sprites=on`: the last frame of the spikes that spring
  from the ground is drawn 3 pixels lower, in line with the frame before
  (in the original it floats above the ground).
- **0.9.5** - A second sound for picking something up from the ground,
  chosen at random with the first.
- **0.9.4** - With `effects=on`, a spell that hits an enemy (such as the
  fireballs against the harpies) makes a dull thud instead of the metal
  sound of the sword.
- **0.9.3** - New pick-up sounds with `effects=on`, after recordings of a
  bag: a soft flap for things taken from the air (Up), something sliding
  into the bag for things taken from the ground (Down). With `effects=off`
  the pick-up tune stays.
- **0.9.2** - A second near thunder (Murk 3 to 5 places away): a bright onset
  and a second roll; N1 or this one at random.
- **0.9.1** - A second thunder overhead (Murk 2 places away or nearer):
  three crackles and a heavy roll; N2 or this one at random.
- **0.9.0** - Near thunder is always the Amiga-style one: N1 at 3 to 5
  places from Murk, N2 at 2 or nearer (the older cracks sounded like an
  instrument).
- **0.8.9** - The soft far thunders (A, A2) without their high hum: the upper
  band is lower, wider and softer.
- **0.8.8** - The Amiga-style far thunders only when Murk is 6 to 8 places
  away; farther away only the soft rumbles.
- **0.8.7** - Four more thunders after the Amiga's: a broad rumble with a
  hissy top. The strong thunder now comes when Murk is 5 places away or
  nearer (was 3), the strongest at 2 or nearer (was 1).
- **0.8.6** - Default frame rate 27. Quieter title bar: no start-up speed
  text, no palette name with Ctrl+F3, no message after a screenshot (it
  showed on screenshots taken by Steam).
- **0.8.5** - Esc on the map goes back to the world like M (it no longer
  reaches the game, which could open the main menu). I or J on the map and
  M or J on the inventory go straight to the inventory, map or journal.
- **0.8.4** - No adapter menu: `adapter=vga` (default), `ega` or `cga` in the
  ini starts the game with that adapter, as `BLADE VGA` does in DOS, still
  with the logo and title screen; `adapter=menu` shows the game's menu.
- **0.8.3** - With AdLib, the pick-up tune plays an octave lower and twice as
  fast (with the chosen instrument).
- **0.8.2** - Near thunder also has two variants at each distance.
- **0.8.1** - Far thunder has two rumbles, chosen at random after each burst
  of lightning.
- **0.8.0** - Thunder after the lightning (`thunder=on`, AdLib only): a soft
  rumble a second or two after the flashes while Murk is far, a crack and a
  heavy rumble right after them when he is near.
- **0.7.9** - When an enemy hits you, AdLib plays an impact with a clean
  metal ring instead of the short tune (`effects=on`).
- **0.7.8** - Two swishes: the long one for the thrust (Ctrl+Right) and the
  low swing (Ctrl+Down), a shorter, sharper one for the overhead (Ctrl+Up)
  and backhand (Ctrl+Left) swings.
- **0.7.7** - New AdLib sound effects (`effects=on`, AdLib only): a swish of
  band noise for every sword swing and a rattling metal sound when you hit
  an enemy, after the Amiga version. Designed with `tools/sfxdesign.c`.
- **0.7.6** - Path 2 is blush by default, like path 10 (the earlier screenshot
  of path 2 was taken while the Amiga faded its colours).
- **0.7.5** - New area palette `blush`, from the Amiga version; path 10 uses
  it by default. All 16 paths now have their Amiga colours.
- **0.7.4** - Path 9 is lavender by default, as on the Amiga.
- **0.7.3** - The red palette (path 7) now has the exact colours of the Amiga
  version.
- **0.7.2** - Journal map: only the lines, no square per place. The journal's
  tabs are centred above the parchment.
- **0.7.1** - The places visited are kept in mapped.log instead of the ini
  file (entries of 0.7.0 are moved there). `journal_map=off` turns the map
  and the log off.
- **0.7.0** - Journal tab Mapped (M): the game's map with the places you have
  been, per path a line in its sky colour, the gates you have seen (red =
  you do not have the key yet) and where you are. What you have seen is kept
  per save game in the ini file ([mapped]); the save games stay as the game
  makes them.
- **0.6.5** - The grey-blue palette (path 0) now has the exact colours of the
  Amiga version.
- **0.6.4** - Path 4 is mauve by default, as on the Amiga.
- **0.6.3** - New area palette `rose`, from the Amiga version; path 2 uses it
  by default.
- **0.6.2** - New area palette `mauve`, from the Amiga version; path 12 uses it
  by default.
- **0.6.1** - Esc leaves the inventory screen. Gamepad: B is Esc on the menus,
  map, inventory, laboratory and trade screen; the journal works with the
  d-pad and B.
- **0.6.0** - Journal (J): the scrolls you have found and the hints the
  wizards have told you, on the game's own scroll and in its own font.
- **0.5.16** - Path 14 is green by default, as on the Amiga.
- **0.5.15** - The sepia palette now has the exact colours of the Amiga version
  (path 13).
- **0.5.14** - New setting `white_point`: the colour of white with the CRT
  shader (auto = as the monitor, VGA 7800 K, slightly blue; 6500 = neutral,
  closer to the Amiga colours).
- **0.5.13** - The grey-green palette (paths 3 and 11) now has the exact colours
  of the Amiga version.
- **0.5.12** - M on the map and I on the inventory screen take you back to
  the world (no mouse click needed). The mandrake is red inside and dark
  grey on the outside.
- **0.5.11** - When Murk comes near, the moon no longer turns into a white or
  blue disc: the DOS game's own sky flicker is off (`murk_storm`), the
  lightning stays.
- **0.5.10** - The red mandrake has dark grey shadows instead of black.
- **0.5.9** - The red mandrake has black shadows, so its shape shows.
- **0.5.8** - New area palette `green`, from the Amiga version; path 6 uses
  it by default.
- **0.5.7** - The laboratory has its own colours in VGA also when you open it
  from the trade screen (it kept the colours of the trade screen). No more
  area colours for a moment on the inside of a tower.
- **0.5.6** - Murk's hell in the colours of the Amiga version (brown ground;
  red, orange and yellow flames) in VGA, with `area_colours` on. The sky
  keeps its area colours on the way there.
- **0.5.5** - The mandrake is red in VGA, as on the Amiga, instead of
  white (`amiga_sprites`).
- **0.5.4** - New area palette `lavender`, from the Amiga version; path 1
  uses it by default.
- **0.5.3** - The area colours stay on in the storm when Murk is near (they
  fell back to the original colours). Paths 3 and 11 are grey-green by
  default, as on the Amiga.
- **0.5.2** - The area colours no longer drop back to the original colours
  on screens with a lot of dark foreground (trees, rocks): outside is now
  recognised by the sky colours themselves, not by how much of the screen
  they fill.
- **0.5.1** - No lightning and no area colours on the title screen. Ctrl+F3
  shows the path and place you are on (for setting `area_palettes`) and
  where Murk is.
- **0.5.0** - Colours per area in VGA mode, with the palettes of the Amiga
  version (`area_colours`, `area_palettes`).
- **0.4.1** - The pause between bursts of lightning is set in the ini file
  (`lightning_pause`, default 6-20 s, more often than in 0.4.0), and the
  storm grows when Murk comes near (`lightning_murk`).
- **0.4.0** - Lightning in the sky, as in the Amiga version (`lightning=`).
  `tools/bwunpack.py` unpacks the graphics files of the game.
- **0.3.2** - "Load saved game" shows the list of saved games again. Since
  0.2.0 the click could still be seen in the next menu, which then loaded
  the game under the pointer at once. A click is now shown to the game until
  its next frame, or until it goes to DOS to list or load files.
- **0.3.1** - Choice of AdLib instrument (`instrument=`): clarinet (the new
  default, darker than in 0.3.0), flute, organ or marimba.
- **0.3.0** - The sound effects are played on an emulated AdLib card
  (`sound=adlib`, the default; `pcspeaker` for the original sound; Ctrl+F4).
- **0.2.1** - The start-up (adapter menu, logo, title screen) runs at the
  old speed again (`intro_cycles`). The emulated clock of DOS now follows the
  emulated time completely: the game times its logo and title screen with it,
  and the hours, minutes and seconds came from the real clock while the
  hundredths came from the emulated one, which made the title screen too
  short at a high speed and its length unpredictable.
- **0.2.0** - Steady speed: the game runs at a fixed frame rate
  (`frame_rate`, default 25) instead of slowing down on busy screens. The
  emulator skips the game's wait loops, so it needs much less of your PC. An
  ini file of 0.1.x gets the new speed settings; its `cycles` value is not
  carried over, as it now means something else.
- **0.1.2** - The pointer stays where you clicked after a menu choice. The game
  resets the mouse driver after every choice, and a real driver then moves
  the pointer to the middle of the screen.
- **0.1.1** - The screen stays black at start-up until the adapter menu
  appears (the emulated BIOS filled the CGA screen with text-mode blanks,
  which showed as stripes). One click is one action in the menus.
- **0.1.0** - First version.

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
