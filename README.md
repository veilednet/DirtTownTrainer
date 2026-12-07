<div align="center">

# Dirt Town Trainer

**An in-game cheat menu for [Dirt Town](https://store.steampowered.com/search/?term=Dirt%20Town), styled to look like the game's own paper notes.**

Money · teleports and fly · engine and hydraulics power · a map with waypoints · weather, snow and time of day ·
dynamite and drilling · dirt bike and tow chains · game speed · HUD overlays. Every hotkey can be changed.
Works on both Steam branches of the game: the public one and the staging beta.

[![Download](https://img.shields.io/github/v/release/veilednet/DirtTownTrainer?label=download&style=for-the-badge&color=2b2b2b)](https://github.com/veilednet/DirtTownTrainer/releases/latest)
![Game version](https://img.shields.io/badge/Dirt%20Town-0.1.0%20public%20%26%20staging-6b8e23?style=for-the-badge)
![Platform](https://img.shields.io/badge/Windows-x64-0078d4?style=for-the-badge)
![License](https://img.shields.io/badge/license-MIT-lightgrey?style=for-the-badge)

<img src="docs/images/hero.png" alt="Five pages of the trainer menu: Balance, Teleport, Map, Blasting, Weather" width="100%">

</div>

---

## Contents

- [Install](#install)
- [Using it](#using-it)
- [Features](#features)
- [The mod loader (version.dll)](#the-mod-loader-versiondll)
- [Compatibility and safety](#compatibility-and-safety)
- [Troubleshooting](#troubleshooting)
- [Uninstall](#uninstall)
- [Building from source](#building-from-source)
- [Credits and license](#credits-and-license)

---

## Install

1. Download **`DirtTownTrainer_1.2.zip`** from the [latest release](https://github.com/veilednet/DirtTownTrainer/releases/latest).
2. Open the game folder: in Steam, right-click **Dirt Town** → **Manage** → **Browse local files**.
3. Unzip everything **into that folder**, so `version.dll` sits next to `dirttown.exe`. If Windows asks whether to replace `version.dll`, choose **Replace** (see [the mod loader](#the-mod-loader-versiondll)):

   ```
   Dirt Town\
   ├── dirttown.exe
   ├── version.dll                  ← the mod loader 1.8.2 (from the zip)
   └── mods\
       └── trainer\                 ← the trainer (from the zip)
           ├── dt_trainer.dll
           ├── README.txt
           ├── LICENSES.txt
           ├── assets\fonts\*.ttf
           └── loader\              ← a copy of the same loader, and ABOUT THE MOD LOADER.txt
   ```

4. Start the game from Steam as usual. When the trainer is ready, a note in the corner says
   **"Trainer ready: Insert opens the menu"**.

You don't need an installer, an injector or admin rights, and you don't need to install a Visual C++ runtime.

## Using it

| Key | What it does |
|---|---|
| **Insert** | Opens or closes the menu |
| **Delete** | Switches everything off and puts every value the trainer changed back to normal |
| **End** | Turns all other hotkeys off, so they never clash with the game's keys. Press it again to turn them back on |
| F2 / F4 / F6 | Teleport to the crosshair / jump 25 m forward / go back to where you were before the last teleport |
| F3 | Fly on or off (Space up, Ctrl down, Shift fast) |
| F5 | Unflip the machine you are in |
| Left Alt (hold) | Engine boost |
| Backspace | Back to the machine you last drove |
| PgUp / PgDn / Home | Game speed ×2 / ½ / normal |

Every key can be changed on **Game → Keys**:

- Click a key, then press the new one.
- Right-click a key to put its default back.
- **X** leaves a line without a key.
- **Use hotkeys** switches every hotkey off at once. The menu key always works.

The menu has five tabs (Money, Move, Vehicle, World, Game), and each tab has a row of pages under it. Each page fits on one screen, so you never have to scroll. A red dot next to a page name means something on that page is switched on.

The trainer remembers your settings, saved spots, waypoints, keys and where you left the menu between game launches. The menu's size follows your screen resolution (larger on 1440p and 4K), and you can change it on **Game → Trainer**.

## Features

> The screenshots come from the trainer's preview renderer (`tools/preview.cpp`), which draws the real menu code with sample values. That is why some controls show as greyed out.

### 💰 Money

| | |
|---|---|
| <img src="docs/images/balance.png" width="420"> | **Balance**: see your money, set it to any amount, add +1K to +1M, or **lock** it so anything you spend comes straight back. Money you earn is kept. |
| <img src="docs/images/earnings.png" width="420"> | **Earnings**: multiply what every sale pays, make recovering machines free, and add a passive income per minute. |
| <img src="docs/images/trucks.png" width="420"> | **Trucks**: sell trucks leave sooner, even with a part load. |
| <img src="docs/images/shop.png" width="420"> | **Shop**: sells every machine the game ships but never offers (excavator, dozer, loader, hauler, hooklift, crusher, feeder …) at the forward station. **Everything is free** sets every price to $0. Machines cut from the game join the list when another mod supplies their models. Nothing on disk is replaced. |
| <img src="docs/images/session.png" width="420"> | **Session**: time played, loads sold, sales, recovery fees, balance change, distance driven and walked, and earnings per hour. |

### 🧭 Move

| | |
|---|---|
| <img src="docs/images/teleport.png" width="420"> | **Teleport**: to the crosshair, forward a set distance, back again, or to the forward station. You can also type coordinates. **Saved spots** are kept per site. |
| <img src="docs/images/fly.png" width="420"> | **Fly / noclip**: fly through anything with W A S D, Space and Ctrl, with an adjustable speed and fast speed. The trainer can set you down when you stop. |
| <img src="docs/images/on-foot.png" width="420"> | **On foot**: walk, run, jump and swim speed. Carry heavier rocks and reach further for them. |

### 🚜 Vehicle

| | |
|---|---|
| <img src="docs/images/engine.png" width="420"> | **Engine**: engine power, top speed and brakes for every machine, a hold-to-boost key, presets (Stock / Fast ×2 / Monster ×5), and **unflip**. |
| <img src="docs/images/arms.png" width="420"> | **Arms**: hydraulic speed and strength for excavators, loaders, dozer blades, hooklifts, hauler beds and the pickup's winch. |
| <img src="docs/images/bike.png" width="420"> | **Bike**: **Stay on the bike**. Hard landings and hits no longer throw you off the dirt bike. |
| <img src="docs/images/chains.png" width="420"> | **Chains** *(staging branch)*: **Chains never snap**, for tow chains and winch lines, and **More tow chains**, so the site holds 64 before the oldest is put away. The public branch's chains never snap and have no limit, so there is nothing to change there. |

### 🌍 World

| | |
|---|---|
| <img src="docs/images/map.png" width="420"> | **Map**: a top-down map of the site. Click to teleport there. Right-click to put down a numbered waypoint, which also shows in the world as a red tag with its distance. Your saved spots appear as diamonds. Everything is kept per site. |
| <img src="docs/images/weather.png" width="420"> | **Weather & time**: hold rain, snowfall, temperature and ground wetness at your own values, or use a preset (Clear, Shower, Downpour, Snow, Blizzard). Change the season. Time of day can follow the site, hold an hour, or run a day/night cycle of any length. |
| <img src="docs/images/sky.png" width="420"> | **Sky**: wind strength and direction for rain and snow, and brighter nights. **Lay snow** (10 cm / 30 cm / 1 m) through the game's own routine, and **Melt it all**, which takes every bit of snow off the whole site in a second or two, whether it was laid or fell. |
| | **Trees**: how many trees on the site are standing, fallen or cut into logs. **Clear them all** takes every tree that is down off the site at once (knocked over, pushed over, run into or felled), through the same routine the game uses when a machine crushes a log to dust. Standing trees stay. |
| <img src="docs/images/blasting.png" width="420"> | **Blasting**: unlimited dynamite, charges placed instantly, no fuse delay, no safety distance, drill speed up to instant, deeper holes, longer drill reach, bigger blasts and harder throws. |
| <img src="docs/images/machines.png" width="420"> | **Machines**: every machine on the site, with where it is and how far away. **Go** takes you to it, **Bring** puts it in front of you, and **Line up all here** brings them all. The site's own sell-point load-out is never moved. |

### ⚙️ Game

| | |
|---|---|
| <img src="docs/images/speed.png" width="420"> | **Speed**: slow motion or fast forward, from ⅛× to 16×. |
| <img src="docs/images/hud.png" width="420"> | **HUD**: speedometer (km/h or mph), compass, top speed, FPS, position, crosshair dot, and machine name labels in the world. |
| <img src="docs/images/keys.png" width="420"> | **Keys**: change every hotkey, or switch them all off. |
| <img src="docs/images/trainer.png" width="420"> | **Trainer**: menu size, and **Switch everything off**. |

## The mod loader (version.dll)

Dirt Town has no built-in mod support, so the release includes a small **mod loader**. It does three things:

1. **It is a proxy `version.dll`.** Windows loads a DLL from the game folder before the system one. The loader passes every real `version.dll` function on to the system copy in `C:\Windows\System32`, so the game and Steam work exactly as before.
2. **It loads code mods.** At startup it loads every `mods\<mod name>\*.dll`. That is how `mods\trainer\dt_trainer.dll` gets into the game: there is no injector and nothing runs outside the game.
3. **It lets mods replace data files.** A loose file at `mods\<mod name>\override\<path>` is used instead of the copy packed in the game's `data.pack`, for example `mods\mymod\override\props.toml`. It also copies sites a mod ships in `mods\<mod name>\sites\` into your player profile.

It writes **`mods\modloader.log`**, which lists every mod found, every DLL loaded and every file overridden. If something doesn't load, look there first.

- **Only one `version.dll` can be in the folder.** This release ships *Dirt Town Mod Loader 1.8.2*, the same loader as my other Dirt Town mods (Heavy Haul, Cedar Creek, Diesel Smoke): all of those mods share it, and the newest one works for every mod, so when Windows asks whether to replace `version.dll`, choose **Replace**. The version is on the first line of the log (or right-click `version.dll` → **Properties** → **Details**).
- **The newest loader puts itself back.** The zip also keeps a copy in `mods\trainer\loader\version.dll`. At every game start the loader (1.6 or newer) checks each `mods\<mod>\loader\version.dll` and, if one is newer than the `version.dll` next to `dirttown.exe`, puts it in place for the next start. So installing an older mod over a newer loader sorts itself out within two starts of the game. Trainer 1.1 and older shipped loader 1.2, which can't do this; installing it after Heavy Haul could stop Heavy Haul's trailers, straps and smoke from working.
- Loader 1.8.2 also has a few features of its own, outside the trainer: **F10** in a site opens a spawner sheet with every machine, attachment and trailer (the key is set in `mods\modloader.ini`), and **L** straps down loads on Heavy Haul's flatbed and lowboy trailers. See `mods\trainer\loader\ABOUT THE MOD LOADER.txt`.
- Antivirus programs sometimes flag proxy DLLs only because of what they are. The full source is in [`modloader/src/loader.cpp`](modloader/src/loader.cpp), and you can build it yourself.

More for mod authors: [`modloader/README.md`](modloader/README.md).

## Compatibility and safety

- **Built for Dirt Town 0.1.0, both Steam branches:** the public one (build `32f1c090b71d`) and the **staging** beta (build `9b728dc85f75`). At start the trainer reads which build is running and uses that build's addresses; the menu's status line shows it when you hover it. Pages for things only one branch has say so on the other.
- **Game updates are handled safely.** The trainer checks the game's code before it touches anything. If the game has been updated, the menu says **"GAME VERSION NOT SUPPORTED · THE TRAINER STAYS OFF"** and changes nothing, so it cannot break your site. Wait for a trainer update.
- **Everything can be undone.** Delete (or *Switch everything off*) puts every value back. Unloading the trainer does the same.
- **Multiplayer:** the trainer is meant for single-player. In someone else's game, the host controls the weather, snow and other shared things, and those pages are greyed out. Never use it to spoil someone else's game.
- **No network:** the trainer sends nothing anywhere.
- **No anti-cheat:** Dirt Town has none. This is a single-player trainer, the same idea as a Cheat Engine table but easier to use.

## Troubleshooting

| Problem | What to do |
|---|---|
| No "Trainer ready" note, and Insert does nothing | Check that `version.dll` is next to `dirttown.exe` and not inside a sub-folder. Open `mods\modloader.log`: it should say `code mod loaded: ...dt_trainer.dll`. |
| `modloader.log` is missing | The loader didn't start. Your antivirus may have quarantined `version.dll`: restore it and add an exception for the game folder. |
| "Game version not supported" | The game has updated (on the branch you play). The trainer stays off until a new release. The log names the build it found. |
| Snow comes back after Melt it all | It's still snowing and freezing. Pick **Clear** on **World → Weather** first. |
| A hotkey clashes with the game | Change it on **Game → Keys**, clear it with **X**, or press **End** to turn all hotkeys off. |
| The menu is too big or too small | Change **Menu size** on **Game → Trainer**. |
| Something looks wrong | Press **Delete** to put everything back. The trainer's log is `%TEMP%\dt_internal.log`. Please include it when you [open an issue](https://github.com/veilednet/DirtTownTrainer/issues). |

Settings, saved spots and waypoints are stored in `%LOCALAPPDATA%\DirtTownTrainer\`. To reset the trainer completely, delete that folder.

## Uninstall

Delete the `mods\trainer` folder. Also delete `version.dll` if no other mod needs it. Steam's **Verify integrity of game files** does not remove mods, but it doesn't need to: the game itself is never modified.

---

## Building from source

### Requirements

- Windows 10/11 x64
- **Visual Studio 2022 or newer** (Community is free) with the **Desktop development with C++** workload. The build scripts find it with `vswhere`, so you don't need a developer prompt.
- Python 3.8+ for packaging and the dev tools, plus Pillow if you want to re-make the screenshots.

### Build

```powershell
git clone --recursive https://github.com/veilednet/DirtTownTrainer.git
cd DirtTownTrainer
.\build.bat                 # -> build\dt_internal.dll   (the trainer)
.\modloader\build.bat       # -> modloader\build\version.dll   (the loader, to work on it)
python package.py           # -> dist\DirtTownTrainer_1.2.zip
```

`package.py` packs the released loader, `modloader\release\version.dll`, never the one in `modloader\build`: `modloader\release\loader_pack.py` puts it at the zip's root and in `mods\trainer\loader\`, the same way every mod that shares this loader packs it. `python package.py --dll PATH` packs another trainer DLL than `build\dt_internal.dll`.

Dear ImGui is a git submodule (`third_party/imgui`, pinned to the docking-branch commit the trainer was built with). If you cloned without `--recursive`, run `git submodule update --init`. GitHub's "Source code" zips don't include submodules, so clone with git instead.

`python package.py --install` also copies the files into your game. It finds the game through `%DIRT_TOWN_DIR%`, the folder the project sits in, or your Steam libraries, or you can pass the folder: `python package.py --install "D:\Games\Dirt Town"`. Close the game first, because Windows locks `version.dll` while the game is running.

Everything is built `/MT` (static runtime). The DLLs import only Windows system libraries.

### Fast iteration

| Tool | What it's for |
|---|---|
| `python inject.py` | Loads `build\dt_internal.dll` into the **running** game and unloads the previous build first. Rebuild, run it again, and see the change without restarting the game. |
| `start_with_cheats.bat` | Waits for the game to start, then injects. This is for development; players use the mod loader. |
| `tools\preview.bat` → `build\preview.exe` | Draws every page of the menu off-screen into `build\preview\*.bmp`, with a fake session and no game. Use it for layout work and screenshots. |

### Project layout

```
src/
  dllmain.cpp        entry point; hooks DXGI Present/ResizeBuffers (D3D12) and the window procedure, draws the menu
  game.cpp / .h      everything that reads or writes the game: finds the session, checks the game build, offsets
  menu.cpp / .h      the menu window: tabs, pages, header, toasts
  ui.cpp / .h        the paper-note widgets (rows, toggles, sliders, picks, buttons)
  keys.cpp / .h      the hotkey table and the key capture on the Keys page
  settings.cpp / .h  settings.ini (written to a temp file, then swapped in)
  paths.cpp / .h     Unicode-safe paths (%LOCALAPPDATA%, %TEMP%, game and module folders)
  features/*.cpp     one file per page: money, teleport, fly, vehicle, weather, map ...
modloader/           the proxy version.dll mod loader (separate DLL, separate build)
tools/               preview renderer, Visual Studio locator
assets/fonts/        the fonts the menu uses (the same files the game ships)
third_party/imgui/   Dear ImGui (core + win32/dx11/dx12 backends)
docs/images/         README screenshots
```

### Adding a feature

Each page is a self-contained `Feature`. Add `src/features/myfeature.cpp`:

```cpp
#include "../feature.h"
#include "../game.h"
#include "../ui.h"

struct MyFeature : Feature {
    bool on = false;
    const char* Name() override { return "My feature"; }   // heading on the page
    const char* Page() override { return "Mine"; }         // name in the tab's page row
    const char* Tab()  override { return "World"; }        // Money, Move, Vehicle, World or Game
    int Order() override { return 50; }                    // position among the tab's pages

    void Draw() override {                                 // only while the menu is open
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        ui::Toggle("Do the thing", &on, "What it does, in one line.");
    }
    void Tick() override { /* every frame: apply `on` with game::Read / game::Write */ }
    void Reset() override { on = false; }                  // Delete / Switch everything off
    void Shutdown() override { /* put back what you changed */ }
};
REGISTER_FEATURE(MyFeature);
```

`build.bat` compiles every file in `src\features\*.cpp`, so you don't have to list it anywhere. A few rules the existing features follow:

- **Remember the original and write it back.** On Reset and Shutdown, restore it only if the value still equals what you wrote.
- **Read through `game::Read`/`ReadAt`.** They are guarded against bad pointers, and the session can disappear at any moment (main menu, loading a new site).
- **Call game functions only from the game thread** (`game::OnMainThread()`), after checking their bytes with `game::Prolog`. If the game updates, the feature then switches itself off instead of crashing.
- Settings go through `settings::F/B/Set` in `LoadSettings`/`SaveSettings`, and are clamped when read back.

## Credits and license

- Trainer and mod loader: MIT. See [LICENSE](LICENSE).
- [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut: MIT.
- Fonts in `assets/fonts` are unmodified copies of the ones the game ships. Roboto is under the Apache 2.0 / SIL OFL 1.1 licenses, and Courier Prime under SIL OFL 1.1. See `LICENSES.txt` in the release.

This is a fan-made project. It is **not affiliated with or endorsed by the developers of Dirt Town**. No game files are included or redistributed. Use it at your own risk, and support the game by buying it.
