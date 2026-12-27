r"""Builds the trainer's release folder, mod\ (it ships as mods\trainer; dev\pack.py zips it for Nexus Mods).

    mod/dt_trainer.dll         the trainer (build/dt_internal.dll, or --dll)
    mod/assets/fonts/*.ttf     the faces its menu is set in
    mod/README.txt, LICENSES.txt, mod.toml
    mod/override/...           the shop's cut machines (kept in mod\ itself, not written here)

No version.dll: the Dirt Town Mod Loader 4.1.6 is its own download and starts mods/trainer/dt_trainer.dll.

Run build.bat first, then
    python package.py                       copies the trainer into mod\
    python package.py --dll PATH            ... that trainer DLL instead of build/dt_internal.dll
    python ..\pack.py trainer               then makes dev\releases\DirtTownTrainer_<version>.zip
"""
import pathlib, re, shutil, sys

HERE = pathlib.Path(__file__).resolve().parent
VERSION = re.search(r'TRAINER_VERSION "([^"]+)"', (HERE / 'src' / 'version.h').read_text()).group(1)
DLL = HERE / 'build' / 'dt_internal.dll'
if '--dll' in sys.argv:
    i = sys.argv.index('--dll')
    DLL = pathlib.Path(sys.argv[i + 1]).resolve()
    del sys.argv[i:i + 2]
FONTS = sorted((HERE / 'assets' / 'fonts').glob('*.ttf'))

README = r'''Dirt Town Trainer, version {v}

An in-game menu for Dirt Town, drawn in the game's own paper-and-ink look: money, walking
and flying, vehicle power and brakes, hydraulics, teleports, a machine list,
a map with waypoints, weather and time of day, dirt bike and tow chains, an overlay and game speed.
Meant for single-player sites.

NEW IN {v}
  - Fixed on both staging4 and both staging5 builds: "Line up all here" finds the machines, boost reaches every
    machine of the same kind again, and "Put the feeder back" uses the spot the site gave it.
  - Works on staging5 d92831bb5c11 (Steam build 27700264, December 26), with Mod Loader 4.1.7 or newer,
    and on staging5 b9b1e6c63227 (Steam build 27678834, December 25).
    The builds before it, public 8bc760ee0dcf and both staging4 builds included, still work.
  - World tab, Sky: "Melt it all" takes the snow off dug and worked ground too on both staging4 builds
    (c0b48cb517ec and 778e4f870e24). It left that snow there and said there is no snow on the ground.

NEW IN 1.7.3
  - Fixed on staging4 778e4f870e24: the weight you can carry, the reach for a rock, tow chains and
    "Load charges instantly" wrote to the wrong place or did nothing.
  - Swim speed works. It changed how far ahead a called machine shows up instead of how fast you swim,
    on every build that could be checked.

NEW IN 1.7.2
  - Works on staging4 778e4f870e24 (Steam build 27634278, December 23), with Mod Loader 4.1.3.
    The builds before it, public 8bc760ee0dcf included, still work.

NEW IN 1.7.1
  - Vehicle tab, Engine: power, top speed and boost work on modded machines with tracks or a wheel drive too
    (dozers, excavators, track loaders ...), on 8bc760ee0dcf and c0b48cb517ec. Only modded trucks were found before.
    Brakes does not change these machines yet.

NEW IN 1.7.0
  - Works on staging4 c0b48cb517ec (Steam build 27601761, December 22) and on the public
    December 20 update 8bc760ee0dcf (Steam build 27535554), with Mod Loader 4.1.2.
  - Fixes a crash with engine or hydraulic boosts on when a machine is ordered, sent back or removed.
    Boosts are only written to machines the game still has, and stock values are put back safely.
  - Fixes the crash at the main menu with the Steam overlay on, when the game was slow to start.
  - A menu key on Right Shift, Right Ctrl or Right Alt works now. Insert always opens the menu as well,
    unless another hotkey uses it. Your keys are kept in %LOCALAPPDATA%\DirtTownTrainer\settings.ini.
  - World tab, Weather: rain, snowfall, temperature and wetness are right on staging3 6b14b4017d86 as well.
  - Night brightness and the time of day work again. They had looked in the wrong place since 4b79ec0bbdee.
  - Melting the snow works again on a6b08be93651 and later.
  - The tags at the top of the menu (ENGINE x5, WEATHER ...) open their page when you click them.
  - Buttons and notes no longer say "none" for a hotkey you have not set.
  - The menu shows its own version, and Game > Trainer shows the game version it found. On a game version it
    does not know, every page says so.
  - Clearing fallen trees and staying on the bike follow the changes in staging4.

NEW IN 1.5.9
  - Works on staging3 a6b08be93651 (Steam build 27427751) with Mod Loader 4.0.4.
  - Reads staging3 road-drive torque, speed and braking from the mod item.
    Trucks sharing a drive use the same multiplier and all show the settings.
    Unpowered trailer dollies are excluded.

NEW IN 1.5.8
  - Adds staging3 2d4db417ddf2 with Mod Loader 4.0.2. Updates the balance, sky and machine fields.
  - Insert now catches short taps.

NEW IN 1.5.7
  - Works on the December 13 game update, public build 25c710534b58
  - Needs the Dirt Town Mod Loader 4.0.1 on that build

NEW IN 1.5.6
  - Works on the staging2 build 3c3449b46d64
  - Weather page: rain, snow, temperature and ground wetness read and set the right values again
    on 48a77946f76f, 5c25db8fe242 and 4b79ec0bbdee (1.5.2 to 1.5.5 looked in the wrong place)
  - Works with the Dirt Town Mod Loader 3.0.0 and 4.0

NEW IN 1.5.5
  - Works on the staging2 build 4b79ec0bbdee and still on public 5c25db8fe242
  - Made for the Dirt Town Mod Loader 3.0.0

NEW IN 1.5.4
  - On 5c25db8fe242: machine and player positions read right again (map, machine list,
    teleport back to a machine), and crew pay, respawn fee, blasting and the site name are
    found straight away

NEW IN 1.5.3
  - Works on 5c25db8fe242, public and staging (Dirt Town 0.2.0, 2026-12-10, the new mod system with
    wheels and articulated steering)
  - A few figures the game moves around between updates (crew pay, respawn fee, blasting, the
    site's name) are now looked up when a site loads, so the menu keeps working if they shift,
    and a figure it can't find is left alone instead of being written somewhere wrong

NEW IN 1.5.2
  - Works on the staging build 48a77946f76f (Dirt Town 0.2.0, 2026-12-09)
  - Engine and hydraulics pages look further into a machine, so they also find
    machines on 0.2.0 48a77946f76f, the game's own mod machines included
  - The menu now names 9b728dc85f75 as the public build

NEW IN 1.4.1
  - On some PCs the menu kept saying "Load into a site" with a site open. The trainer now looks for
    the site on the thread that draws the game, closely enough to find it wherever it sits, and
    writes to its log (%TEMP%\dt_internal.log) what it looked at while it finds none.
  - Playing together: the game lets you join only a host whose game data matches yours, and the
    trainer's cut machines change that data. Everyone needs the same mods (or none) to join.

NEW IN 1.4
  - Made for the Dirt Town Mod Loader 2.4. The zip no longer carries version.dll: install the
    loader once, on its own.
  - The shop's missing machines come with the trainer: the models of the machines the game
    has cut (tractor, snowmobile, medium loader, bale trailer ...) are in mods/trainer/override,
    so "Sell every machine at the station" lists them too. This replaces the separate
    Shop Unlock Models download (delete mods/shop_unlock_models if you have it).

INSTALL
  1. Install the Dirt Town Mod Loader 4.1.6 first (its own download): version.dll next to
     dirttown.exe. The loader starts the trainer.
  2. In Steam, right-click Dirt Town > Manage > Browse local files (the folder with dirttown.exe).
  3. Open the zip and drag the mods folder in it into that folder. Start the game as usual.
  A note at the top of the screen says "Trainer ready" once you are in (below the mod
  loader's own note).

USE
  Insert opens or closes the menu unless you have saved a different menu key.
  When flying, use WASD to move, Space to rise, Ctrl to descend and Shift to fly fast.
  Q and E turn the machine. Other shortcuts are unassigned by default.
  Game > Keys lets you assign shortcuts.
  Game tab, Keys: every hotkey, each changeable. Click a key and press the new one;
  right-click puts its first key back, X leaves it without a key. "Use hotkeys" there
  switches them all off or on; the menu key always works.
  Every setting, key and the menu's place are kept between game starts.
  Each tab has a row of pages under it (Money: Balance, Earnings, Shop, Session ...). One page
  shows one thing, whole, so there is nothing to scroll. A red dot beside a page's name means
  something on it is switched on.

LANGUAGES AND KEYBOARDS
  The menu is in the game's language, picked the way the game picks it: the language set in
  the game's options, else Steam's language for Dirt Town, else Windows'. All 25 of the game's
  languages are in (Japanese, Korean and Chinese use the game's own fonts). Change the
  language in the game and the menu follows within a second.
  Keys work by where they sit on the keyboard, as the game's own keys do, so flying is the
  same four keys on AZERTY, QWERTZ, Dvorak or a Cyrillic layout. The menu names each key the
  way your keyboard prints it (Z Q S D on AZERTY).

WHAT THE FILES DO
  mods/trainer/dt_trainer.dll       the trainer (the Mod Loader starts it with the game)
  mods/trainer/assets/fonts         the fonts of its menu
  mods/trainer/override/machines    the models of the machines the game has cut, for the shop
                                    (they come from an earlier build of the game)
  mods/trainer/override/ui          their shop pictures
  mods/trainer/mod.toml             its name and version for the Mod Loader

  The Mod Loader also has its own keys, outside the trainer: F10 in a site opens its spawner
  sheet (mod_configs\mod_loader.ini changes the key).

  Settings are kept in %LOCALAPPDATA%\DirtTownTrainer\settings.ini.
  A log is written to %TEMP%\dt_internal.log.

UNINSTALL
  Delete the mods/trainer folder.

NOTES
  Built for Dirt Town 0.1.0 public (9b728dc85f75, and the older 32f1c090b71d), and the staging builds
  d688fe6ae923, 0.2.0 6567e33bb70c, 0.2.0 48a77946f76f, 0.2.0 5c25db8fe242, 0.2.0 4b79ec0bbdee, 0.2.0 3c3449b46d64,
  0.2.0 25c710534b58, staging3 2d4db417ddf2, a6b08be93651 and 6b14b4017d86, 0.2.0 8bc760ee0dcf (public,
  December 20) and staging4 c0b48cb517ec (December 22) and 778e4f870e24 (December 23) and staging5 b9b1e6c63227 (December 25) and d92831bb5c11 (December 26). The trainer reads which one is running at start. If the game updates, the menu says "game version not supported"
  and the trainer leaves the game alone (nothing is changed, nothing can break your site)
  until a trainer update for the new version is out.
  Money tab, Shop: "Sell every machine at the station" puts the machines the game ships but
  never sells (excavator, dozer, loader, hauler, truck, hooklift, tipper, dirt bike, crusher,
  feeder) on the forward station's board. Nothing on disk is replaced; off, they leave the
  shop again and what you bought stays yours. The machines cut from the game (tractor,
  snowmobile, medium loader, bale trailer ...) join the list with them: their model files come
  with the trainer (mods/trainer/override/machines).
  World tab, Weather: tick "Set the weather myself" (or pick Clear, Shower, Downpour, Snow,
  Blizzard) to hold rain, snowfall and temperature at your figures; untick it and the season's
  own weather comes back. Season uses the game's own routine. Time of day can follow the site,
  be held at an hour, or run as a day and night cycle. In someone else's multiplayer game the
  host decides the weather and the page is greyed out.
  World tab, Blasting: unlimited dynamite (the game lets 3 charges stand at once), charges
  that go into their hole at once (no waiting through the animation), no firing delay, no safety distance, a drill speed slider
  from 1x up to instant, deeper holes, longer drill reach, bigger blasts and harder throws.
  Only the game's own figures are changed; off, they are put back.
  World tab, Sky: wind strength and direction for rain and snow, night brightness, and the
  game's own "lay snow" (10 cm, 30 cm or 1 m) on sites that have snow. "Melt it all" takes
  every bit of snow off the ground in a second or two: laid or fallen.
  World tab, Trees: how many trees on the site are standing, fallen or cut into logs, and
  "Clear them all", which takes every tree that is down off the site at once (knocked over,
  pushed over, run into or felled), the way the game does when a log is crushed to dust.
  World tab, Map: click to teleport. Right click puts a numbered waypoint down (right click it
  again to take it away); waypoints show in the world as red tags with their distance and are
  kept per site. The saved spots of Move, Teleport are on the map too (diamonds): click one to
  go there. Saved spots and waypoints belong to the site they were made on.
  The menu's size follows your screen (larger on 1440p and 4K); Game tab, Trainer sets it.
  Money tab, Trucks: faster sell trucks that leave sooner with a part load.
  Money tab, Shop: "Everything is free" sets every price on the station's board to $0.
  Move tab, On foot: carry heavier rocks and reach further for them.
  The site's own load-out (feeder, hooklift trucks, tippers) is never moved by the machine
  list, because the sell point stops working when they are out of place.
  Nothing is sent anywhere: the trainer does not use the network.
'''

LICENSES = '''Dirt Town Trainer bundles:

Dear ImGui (https://github.com/ocornut/imgui), MIT licence.
  Copyright (c) 2014-2026 Omar Cornut. Permission is hereby granted, free of charge, to any person
  obtaining a copy of this software and associated documentation files (the "Software"), to deal in the
  Software without restriction, including without limitation the rights to use, copy, modify, merge,
  publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
  Software is furnished to do so, subject to the following conditions: The above copyright notice and this
  permission notice shall be included in all copies or substantial portions of the Software. THE SOFTWARE
  IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
  WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
  THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
  ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE
  OR OTHER DEALINGS IN THE SOFTWARE.

Fonts in assets/fonts, unmodified, the same files the game ships (the full licence texts are in the
game's own THIRD-PARTY-LICENSES.md, next to dirttown.exe):
  Roboto-Regular.ttf, Roboto-Bold.ttf   Apache License 2.0. Copyright Google 2011.
  Roboto-Medium.ttf, Roboto-Black.ttf   SIL Open Font License 1.1. Copyright 2011 The Roboto Project Authors
                                        (https://github.com/googlefonts/roboto-classic).
  CourierPrime-Regular.ttf, -Bold.ttf   SIL Open Font License 1.1. Copyright 2015 The Courier Prime Project
                                        Authors (https://github.com/quoteunquoteapps/CourierPrime).
'''

MOD_TOML = """# Dirt Town Trainer: an in-game menu (Insert) drawn in the game's own paper-and-ink look.
#   dt_trainer.dll       the trainer; the Mod Loader starts it with the game
#   override/machines    the models of the machines the game has cut, so the shop can sell them
name = "Dirt Town Trainer"
version = "{v}"
loader = "3.0"
description = "In-game menu: money, flying, machine power, hydraulics, teleports, map, weather, time of day, blasting and the shop's cut machines. Insert opens it."
enabled = true
"""


def main():
    if not DLL.exists(): sys.exit(f'missing {DLL}: run build.bat first')
    if len(FONTS) < 6: sys.exit('assets/fonts is incomplete')
    mod = HERE / 'mod'
    texts = {'README.txt': README.format(v=VERSION), 'LICENSES.txt': LICENSES}
    failed = []
    for src, name in [(DLL, 'dt_trainer.dll')] + [(f, 'assets/fonts/' + f.name) for f in FONTS]:
        dst = mod / name
        dst.parent.mkdir(parents=True, exist_ok=True)
        try: shutil.copy2(src, dst)
        except OSError as e: failed.append(f'{name}: {e.strerror}')
    for name, text in texts.items(): (mod / name).write_text(text.replace('\n', '\r\n'), encoding='utf-8', newline='')
    (mod / 'mod.toml').write_text(MOD_TOML.format(v=VERSION), encoding='utf-8', newline='\n')
    if failed: sys.exit('NOT copied (close the game, then run this again):\n  ' + '\n  '.join(failed))
    if not (mod / 'override' / 'machines').is_dir(): print('note: mods/trainer/override (the shop\'s cut machines) is missing')
    print(f'trainer {VERSION} copied into {mod}')


if __name__ == '__main__':
    main()
