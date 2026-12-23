# melonDS for Kuruma de DS

A version of the [melonDS](https://github.com/melonDS-emu/melonDS) Nintendo DS emulator that can play
**クルマでDS (Kuruma de DS)**, with an **English translation** included.

### Why this exists

Kuruma de DS is a rare game that almost nobody has heard of. It was only made for Japan, and it was
made to be played in a car: its cartridge has a Bluetooth chip that connects to the car's navigation
unit, and the game follows the real drive. It shows the map, talks about the towns you pass, and asks
quizzes about them.

That also makes it easy to lose. Without the right navigation unit most of the game can't be reached,
even on a real DS with a real cartridge. This project was made so that it can still be played, by
anyone, in a language more people can read. The emulator pretends to be the car.

### What it adds to melonDS

* **A car navigation (GPS) window.** Choose any place in Japan from a list, by coordinates or on a map,
  set a speed and a direction, and the game drives there.
* **Translation patches.** They are applied as a game loads, without changing your ROM. BPS, IPS and
  xdelta files work, for any DS game.
* **An English translation of Kuruma de DS**, in [translations](./translations): menus, conversation,
  signs, songs, all 12,751 quizzes and all 1,612 sightseeing guides.
* **Maps with English names.** The real maps of Japan the game drives on are drawn with their names in
  Latin letters.

### Get it

1. Download the Windows version from [Releases](https://github.com/Flankrat/melonDS/releases) and unzip it.
   The translation is already installed.
2. Start `melonDS.exe` and open your own dump of the game. **The game is not included.**
3. In the game, register the car navi under Settings > Navi Setup.
4. In melonDS, open **System > Car navigation (GPS)...**, choose a place, and start an outing by car.

[The guide](./docs/kuruma-de-ds.md) has the details: what is and isn't translated, known limits, and
credits. On Linux and macOS, [build it from source](./BUILD.md).

This is an unofficial fork. Please report problems with it here and not to the melonDS team. It isn't
affiliated with Nintendo. The rest of this page is melonDS's own README.

<hr>

<p align="center"><img src="https://raw.githubusercontent.com/melonDS-emu/melonDS/master/res/icon/melon_128x128.png"></p>
<h2 align="center"><b>melonDS</b></h2>
<p align="center">
<a href="http://melonds.kuribo64.net/" alt="melonDS website"><img src="https://img.shields.io/badge/website-melonds.kuribo64.net-%2331352e.svg"></a>
<a href="http://melonds.kuribo64.net/downloads.php" alt="Release: 1.1"><img src="https://img.shields.io/badge/release-1.1-%235c913b.svg"></a>
<a href="https://www.gnu.org/licenses/gpl-3.0" alt="License: GPLv3"><img src="https://img.shields.io/badge/License-GPL%20v3-%23ff554d.svg"></a>
<a href="https://kiwiirc.com/client/irc.badnik.net/?nick=IRC-Source_?#melonds" alt="IRC channel: #melonds"><img src="https://img.shields.io/badge/IRC%20chat-%23melonds-%23dd2e44.svg"></a>
<a href="https://discord.gg/pAMAtExcqV" alt="Discord"><img src="https://img.shields.io/badge/Discord-Kuribo64-7289da?logo=discord&logoColor=white"></a>
<br>
<a href="https://github.com/melonDS-emu/melonDS/actions/workflows/build-windows.yml?query=event%3Apush"><img src="https://github.com/melonDS-emu/melonDS/actions/workflows/build-windows.yml/badge.svg" /></a>
<a href="https://github.com/melonDS-emu/melonDS/actions/workflows/build-ubuntu.yml?query=event%3Apush"><img src="https://github.com/melonDS-emu/melonDS/actions/workflows/build-ubuntu.yml/badge.svg" /></a>
<a href="https://github.com/melonDS-emu/melonDS/actions/workflows/build-macos.yml?query=event%3Apush"><img src="https://github.com/melonDS-emu/melonDS/actions/workflows/build-macos.yml/badge.svg" /></a>
<a href="https://github.com/melonDS-emu/melonDS/actions/workflows/build-bsd.yml?query=event%3Apush"><img src="https://github.com/melonDS-emu/melonDS/actions/workflows/build-bsd.yml/badge.svg" /></a>
</p>
DS emulator, sorta

The goal is to do things right and fast, akin to blargSNES (but hopefully better). But also to, you know, have a fun challenge :)
<hr>

## How to use

Firmware boot (not direct boot) requires a BIOS/firmware dump from an original DS or DS Lite.
DS firmwares dumped from a DSi or 3DS aren't bootable and only contain configuration data, thus they are only suitable when booting games directly.

### Possible firmware sizes

 * 128KB: DSi/3DS DS-mode firmware (reduced size due to lacking bootcode)
 * 256KB: regular DS firmware
 * 512KB: iQue DS firmware

DS BIOS dumps from a DSi or 3DS can be used with no compatibility issues. DSi BIOS dumps (in DSi mode) are not compatible. Or maybe they are. I don't know.

As for the rest, the interface should be pretty straightforward. If you have a question, don't hesitate to ask, though!

## How to build
See [BUILD.md](./BUILD.md) for build instructions.

## TODO LIST

 * better DSi emulation
 * better OpenGL rendering
 * netplay
 * the impossible quest of pixel-perfect 3D graphics
 * support for rendering screens to separate windows
 * emulating some fancy addons
 * other non-core shit (debugger, graphics viewers, etc)

### TODO LIST FOR LATER (low priority)

 * big-endian compatibility (Wii, etc)
 * LCD refresh time (used by some games for blending effects)
 * any feature you can eventually ask for that isn't outright stupid

## Credits

 * Martin for GBAtek, a good piece of documentation
 * Cydrak for the extra 3D GPU research
 * limittox for the icon
 * All of you comrades who have been testing melonDS, reporting issues, suggesting shit, etc

## Licenses

[![GNU GPLv3 Image](https://www.gnu.org/graphics/gplv3-127x51.png)](http://www.gnu.org/licenses/gpl-3.0.en.html)

melonDS is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

### External
* Images used in the Input Config Dialog - see `src/frontend/qt_sdl/InputConfig/resources/LICENSE.md`
