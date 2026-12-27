# Dirt Town Trainer

In game cheat menu for [Dirt Town](https://store.steampowered.com/search/?term=Dirt%20Town), styled like the games own
paper notes. Press Insert in game to open it. Works on both Steam branches, public and staging.

Version 1.7.7. [Download](https://github.com/veilednet/DirtTownTrainer/releases/latest) -
[Nexus page](https://www.nexusmods.com/dirttown/mods/66) - needs the
[Dirt Town Mod Loader 4.1.7](https://www.nexusmods.com/dirttown/mods/87)

<img src="docs/images/hero.png" alt="Five pages of the trainer menu: Balance, Teleport, Map, Blasting, Weather" width="100%">

## IMPORTANT if you had any of my mods before

All my mods run on my mod loader now. Its its own download and none of my mods have `version.dll` in them anymore.
Old versions wont work right with it so uninstall and reinstall everything from scratch:

1. Delete `version.dll` next to `dirttown.exe`
2. In the `mods` folder delete my old folders: `heavy_haul`, `diesel_smoke`, `cab_screen`, `cedar_creek`, `trainer`,
   `dump_truck`, `mod_loader` (and `shop_unlock_models` if you have it)
3. Install the [mod loader 4.1.7](https://www.nexusmods.com/dirttown/mods/87)
4. Redownload each of my mods and drag the `mods` folder from the zip into the game folder

Your trainer settings, saved spots and waypoints are kept.

## Install

1. Install the [mod loader 4.1.7](https://www.nexusmods.com/dirttown/mods/87) first, `version.dll` next to `dirttown.exe`
2. Download `DirtTownTrainer_1.7.7.zip` from the [latest release](https://github.com/veilednet/DirtTownTrainer/releases/latest)
3. In Steam right click Dirt Town > Manage > Browse local files
4. Drag the `mods` folder from the zip into that folder
5. Start the game, a note at the top says "Trainer ready: Insert opens the menu"

```
Dirt Town\
  dirttown.exe
  version.dll           <- the mod loader (its own download)
  mods\
    trainer\            <- from the zip
      dt_trainer.dll
      mod.toml
      override\         <- models of the machines the game has cut, for the shop
```

The cut machines models are in the trainer now so you dont need the Shop Unlock Models mod anymore.

## Keys

| Key | What it does |
|---|---|
| Insert | Opens or closes the menu |
| Space / Ctrl / Shift | Up / down / fast while flying |

The other hotkeys start without a key so they dont clash with the game or other mods: teleport, jump, go back, fly,
unflip, engine boost, back to the machine you last drove, game speed and switch everything off.

Every key can be changed on Game > Keys. Click a key and press the new one, right click puts the default back, X
clears it. Keys you picked yourself in an older version are kept.

The menu is in the language the game is in (all 24 of the games languages) and follows it when you change it in the
game settings. Any keyboard layout works, fly mode reads keys by where they sit like the game does so on AZERTY you
fly with Z Q S D.

The menu has five tabs (Money, Move, Vehicle, World, Game) with pages under each. A red dot next to a page means
something on it is on, and the tags at the top open their page when you click them. Settings, saved spots, waypoints and keys are kept between launches.

## Whats in it

The pictures come from the trainers preview renderer (`tools/preview.cpp`) with sample values, thats why some things
are greyed out.

### Money

| | |
|---|---|
| <img src="docs/images/balance.png" width="420"> | **Balance**: set your money, add +1K to +1M, or lock it so anything you spend comes straight back |
| <img src="docs/images/earnings.png" width="420"> | **Earnings**: multiply what every sale pays, free recovery, passive income per minute |
| <img src="docs/images/trucks.png" width="420"> | **Trucks**: sell trucks leave sooner, even with a part load |
| <img src="docs/images/shop.png" width="420"> | **Shop**: sells every machine the game has but doesnt sell (excavator, dozer, loader, hauler, hooklift, crusher, feeder and more) at the forward station. Everything is free sets every price to $0 |
| <img src="docs/images/session.png" width="420"> | **Session**: time played, loads sold, sales, recovery fees, distance driven and walked, earnings per hour |

### Move

| | |
|---|---|
| <img src="docs/images/teleport.png" width="420"> | **Teleport**: to the crosshair, forward, back again, to the forward station or to coordinates. Saved spots are kept per site |
| <img src="docs/images/fly.png" width="420"> | **Fly / noclip**: fly through anything with W A S D, Space and Ctrl, speed you can change |
| <img src="docs/images/on-foot.png" width="420"> | **On foot**: walk, run, jump and swim speed, carry heavier rocks and reach further |

### Vehicle

| | |
|---|---|
| <img src="docs/images/engine.png" width="420"> | **Engine**: power, top speed and brakes for every machine, hold to boost key, presets (Stock / Fast x2 / Monster x5) and unflip |
| <img src="docs/images/arms.png" width="420"> | **Arms**: hydraulic speed and strength for excavators, loaders, dozer blades, hooklifts, hauler beds and the pickups winch |
| <img src="docs/images/bike.png" width="420"> | **Bike**: stay on the dirt bike, hard landings and hits dont throw you off |
| <img src="docs/images/chains.png" width="420"> | **Chains** (staging): chains and winch lines never snap, and 64 tow chains before the oldest is put away. On public they already never snap |

### World

| | |
|---|---|
| <img src="docs/images/map.png" width="420"> | **Map**: top down map of the site. Click to teleport, right click for a numbered waypoint that also shows in the world with its distance |
| <img src="docs/images/weather.png" width="420"> | **Weather and time**: hold rain, snow, temperature and ground wetness, presets (Clear, Shower, Downpour, Snow, Blizzard), season, and time of day held or on a day/night cycle |
| <img src="docs/images/sky.png" width="420"> | **Sky**: wind for rain and snow, brighter nights, lay snow (10 cm / 30 cm / 1 m) and Melt it all |
| | **Trees**: clear every fallen tree and log off the site at once. Standing trees stay |
| <img src="docs/images/blasting.png" width="420"> | **Blasting**: unlimited dynamite, instant charges, no fuse delay, no safety distance, faster and deeper drilling, bigger blasts |
| <img src="docs/images/machines.png" width="420"> | **Machines**: every machine on the site and how far it is. Go takes you to it, Bring puts it in front of you, Line up all here brings them all |

### Game

| | |
|---|---|
| <img src="docs/images/speed.png" width="420"> | **Speed**: slow motion or fast forward, 1/8x to 16x |
| <img src="docs/images/hud.png" width="420"> | **HUD**: speedometer (km/h or mph), compass, top speed, FPS, position, crosshair dot, machine names in the world |
| <img src="docs/images/keys.png" width="420"> | **Keys**: change every hotkey or turn them all off |
| <img src="docs/images/trainer.png" width="420"> | **Trainer**: menu size, Switch everything off, and which trainer and game version you have |

## Good to know

- Made for Dirt Town 0.1.0 public (build `9b728dc85f75`, and the older `32f1c090b71d`) and the staging builds
  `d688fe6ae923`, 0.2.0 `6567e33bb70c`, `48a77946f76f`, `5c25db8fe242`, `4b79ec0bbdee` and `3c3449b46d64`,
  `25c710534b58`, `2d4db417ddf2`, `a6b08be93651` and `6b14b4017d86`, the current public 0.2.0 `8bc760ee0dcf` and
  staging4 `c0b48cb517ec` and `778e4f870e24` and staging5 `b9b1e6c63227` and `d92831bb5c11`. It checks which build is running and uses the right
  addresses
- When the game updates the menu says GAME VERSION NOT SUPPORTED and the trainer changes nothing until theres a new
  release
- Switch everything off puts every value back
- Made for single player. In someone elses game the host controls weather and snow so those pages are greyed out
- It doesnt send anything anywhere

## Not working?

| Problem | What to do |
|---|---|
| No "Trainer ready" note | Check the loaders `version.dll` is right next to `dirttown.exe`. Open `mods\modloader.log`, it should say `code mod loaded: ...dt_trainer.dll` |
| `modloader.log` is missing | The loader didnt start. Your antivirus may have quarantined `version.dll`, restore it and add an exception for the game folder |
| "Not in a site" while you are in one | Update to 1.4.1 or newer. If it still says so, send `%TEMP%\dt_internal.log`: once a minute it notes where it looked |
| Cant join a friend ("your game data differs") | The game only lets you join a host with the same game data, and the trainers cut machines change it. Everyone needs the same mods, or none |
| Game version not supported | The game updated. The trainer stays off until a new release |
| Snow comes back after Melt it all | Its still snowing, pick Clear on World > Weather first |
| A hotkey clashes with the game | Change it on Game > Keys, or clear it with X |
| Something looks wrong | Use Switch everything off. The log is `%TEMP%\dt_internal.log`, include it when you [open an issue](https://github.com/veilednet/DirtTownTrainer/issues) |

Settings, saved spots and waypoints are in `%LOCALAPPDATA%\DirtTownTrainer\`. Delete that folder to reset the trainer.

## Uninstall

Delete the `mods\trainer` folder. The game files are never changed.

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

## Helping out

The community helps keep this up to date. Fixes, new game builds and features are welcome as pull requests, see [CONTRIBUTING.md](CONTRIBUTING.md).

## Credits and license

- Trainer: MIT. See [LICENSE](LICENSE).
- [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut: MIT.
- Fonts in `assets/fonts` are unmodified copies of the ones the game ships. Roboto is under the Apache 2.0 / SIL OFL 1.1 licenses, and Courier Prime under SIL OFL 1.1. See `LICENSES.txt` in the release.

Fan made, not affiliated with the Dirt Town devs. No game files are included.
