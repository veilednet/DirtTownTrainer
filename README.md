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

The trainer runs on the **Dirt Town Mod Loader 2.0**, a separate download that all of my Dirt Town mods share.

1. Install the mod loader first: `version.dll` next to `dirttown.exe` (see [the mod loader](#the-mod-loader-versiondll)).
2. Download **`DirtTownTrainer_1.4.zip`** from the [latest release](https://github.com/veilednet/DirtTownTrainer/releases/latest).
3. Open the game folder: in Steam, right-click **Dirt Town** → **Manage** → **Browse local files**.
4. Drag the `mods` folder from the zip **into that folder**:

   ```
   Dirt Town\
   ├── dirttown.exe
   ├── version.dll                  ← the Dirt Town Mod Loader 2.0 (its own download)
   └── mods\
       └── trainer\                 ← the trainer (from the zip)
           ├── dt_trainer.dll
           ├── mod.toml
           ├── README.txt
           ├── LICENSES.txt
           ├── assets\fonts\*.ttf
           └── override\            ← the models of the machines the game has cut, for the shop
   ```

5. Start the game from Steam as usual. When the trainer is ready, a note at the top of the screen says
   **"Trainer ready: Insert opens the menu"**.

You don't need an installer, an injector or admin rights, and you don't need to install a Visual C++ runtime.
If you had the separate **Shop Unlock Models** mod, delete `mods\shop_unlock_models`: the trainer brings those models now.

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

### Languages and keyboards

The menu is in the language the game is in: the trainer follows **Settings → Language** in the game, and changing it there changes the menu within a second. With no language picked in the game, it uses the one Steam runs the game in, then Windows' display language, the same order the game itself uses. All 24 of the game's languages are covered: Български, Čeština, Deutsch, Ελληνικά, Español (España), Español (Latinoamérica), Français, Magyar, Bahasa Indonesia, Italiano, 日本語, 한국어, Bahasa Melayu, Nederlands, Polski, Português (Portugal), Português (Brasil), Română, Русский, Türkçe, Українська, Tiếng Việt, 简体中文 and 繁體中文. Japanese, Korean and Chinese use the game's own Noto Sans fonts, read from its `data.pack`.

Any keyboard layout works (AZERTY, QWERTZ, Dvorak, Cyrillic and more). Like the game, fly mode reads keys by where they sit on the keyboard, not by the letter printed on them: on AZERTY you fly with **Z Q S D** and turn a machine with **A / E**, as you walk in the game. Every key name in the menu is the one printed on your keyboard, so the Keys page shows **Ù** or **ß** when you bind them.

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

Dirt Town has no built-in mod support, so the trainer runs on the **Dirt Town Mod Loader**, a small proxy `version.dll`
that is its own download ([GitHub](https://github.com/veilednet/DirtTownModLoader), [latest release](https://github.com/veilednet/DirtTownModLoader/releases/latest)). It passes every real `version.dll` function on to the system copy in `C:\Windows\System32`,
loads every `mods\<mod name>\*.dll` (that is how `mods\trainer\dt_trainer.dll` gets into the game: there is no
injector), and lets mods replace the game's data files with loose files in `mods\<mod name>\override\`. The trainer's
`override\machines` puts the cut machines' models back, so **Sell every machine at the station** can list them.

It writes **`mods\modloader.log`**, which lists every mod found, every DLL loaded and every file overridden. If something
doesn't load, look there first.

- **The trainer needs loader 2.0 or newer.** From 2.0 on, no mod carries its own `version.dll` any more: install the
  loader once and every mod runs on it. The version is on the first line of the log (or right-click `version.dll` →
  **Properties** → **Details**).
- The loader has a few features of its own, outside the trainer: **F10** in a site opens a spawner sheet with every
  machine, attachment and trailer (the key is set in `mod_configs\mod_loader.ini`).
- Antivirus programs sometimes flag proxy DLLs only because of what they are. The loader's full source is public
  ([veilednet/DirtTownModLoader](https://github.com/veilednet/DirtTownModLoader)), and you can build it yourself.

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
| No "Trainer ready" note, and Insert does nothing | Check that the Mod Loader 2.0's `version.dll` is next to `dirttown.exe` and not inside a sub-folder. Open `mods\modloader.log`: it should say `code mod loaded: ...dt_trainer.dll`. |
| `modloader.log` is missing | The loader didn't start. Your antivirus may have quarantined `version.dll`: restore it and add an exception for the game folder. |
| "Game version not supported" | The game has updated (on the branch you play). The trainer stays off until a new release. The log names the build it found. |
| Snow comes back after Melt it all | It's still snowing and freezing. Pick **Clear** on **World → Weather** first. |
| A hotkey clashes with the game | Change it on **Game → Keys**, clear it with **X**, or press **End** to turn all hotkeys off. |
| The menu is too big or too small | Change **Menu size** on **Game → Trainer**. |
| Something looks wrong | Press **Delete** to put everything back. The trainer's log is `%TEMP%\dt_internal.log`. Please include it when you [open an issue](https://github.com/veilednet/DirtTownTrainer/issues). |

Settings, saved spots and waypoints are stored in `%LOCALAPPDATA%\DirtTownTrainer\`. To reset the trainer completely, delete that folder.

## Uninstall

Delete the `mods\trainer` folder. Steam's **Verify integrity of game files** does not remove mods, but it doesn't need to: the game itself is never modified.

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
python package.py           # -> <game>\mods\trainer   (the trainer's mod folder; close the game first)
```

`package.py` copies the trainer DLL (as `dt_trainer.dll`), its fonts, `README.txt`, `LICENSES.txt` and `mod.toml` into
`<game>\mods\trainer`. It finds the game through `%DIRT_TOWN_DIR%`, the folder the project sits in, or your Steam
libraries, or you can pass the folder: `python package.py "D:\Games\Dirt Town"`. `python package.py --dll PATH` copies
another trainer DLL than `build\dt_internal.dll`. The release zip is that folder, zipped (`mods\trainer\...`).

Dear ImGui is a git submodule (`third_party/imgui`, pinned to the docking-branch commit the trainer was built with). If you cloned without `--recursive`, run `git submodule update --init`. GitHub's "Source code" zips don't include submodules, so clone with git instead.

Everything is built `/MT` (static runtime). The DLL imports only Windows system libraries.

### Fast iteration

| Tool | What it's for |
|---|---|
| `tools\preview.bat` → `build\preview.exe` | Draws every page of the menu off-screen into `build\preview\*.bmp`, with a fake session and no game. Use it for layout work and screenshots. Set `DT_LANG` (e.g. `set DT_LANG=ja`) to draw the pages in one of the game's languages. |
| `python tools\lang_strings.py` | After changing any text in the menu: collects every text into `lang\en.json` and lists, per language, what is not translated yet. A translation whose `%d` / `%s` placeholders differ from the English is left out (the English shows). |

### Project layout

```
src/
  dllmain.cpp        entry point; hooks DXGI Present/ResizeBuffers (D3D12) and the window procedure, draws the menu
  game.cpp / .h      everything that reads or writes the game: finds the session, checks the game build, offsets
  menu.cpp / .h      the menu window: tabs, pages, header, toasts
  ui.cpp / .h        the paper-note widgets (rows, toggles, sliders, picks, buttons)
  keys.cpp / .h      the hotkey table and the key capture on the Keys page
  input.cpp / .h     keys by where they sit (the game's scancodes) and key names in the player's keyboard layout
  lang.cpp / .h      the menu in the game's language: finds it as the game does, T("text") translates
  lang_data.cpp      built from lang/*.json by tools/gen_lang.py (build.bat runs it)
  pack.cpp / .h      reads a file (a CJK font) out of the game's data.pack
  settings.cpp / .h  settings.ini (written to a temp file, then swapped in)
  paths.cpp / .h     Unicode-safe paths (%LOCALAPPDATA%, %TEMP%, game and module folders)
  features/*.cpp     one file per page: money, teleport, fly, vehicle, weather, map ...
lang/                en.json (every text of the menu) and one <code>.json per language of the game
tools/               preview renderer, Visual Studio locator, lang_strings.py / gen_lang.py (translations)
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

- Trainer: MIT. See [LICENSE](LICENSE).
- [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut: MIT.
- Fonts in `assets/fonts` are unmodified copies of the ones the game ships. Roboto is under the Apache 2.0 / SIL OFL 1.1 licenses, and Courier Prime under SIL OFL 1.1. See `LICENSES.txt` in the release.

This is a fan-made project. It is **not affiliated with or endorsed by the developers of Dirt Town**. No game files are included or redistributed. Use it at your own risk, and support the game by buying it.
