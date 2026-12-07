r"""Packs the trainer for Nexus Mods / GitHub: dist/DirtTownTrainer_<version>.zip, unzipped into the game folder.

    version.dll                         the Dirt Town Mod Loader (modloader/release, loader_pack.py): loads mods/<mod>/*.dll
    mods/trainer/dt_trainer.dll         the trainer (build/dt_internal.dll, or --dll)
    mods/trainer/assets/fonts/*.ttf     the faces its menu is set in
    mods/trainer/README.txt
    mods/trainer/LICENSES.txt
    mods/trainer/loader/version.dll     the same loader (the newest copy in any mods/<mod>/loader wins at game start)
    mods/trainer/loader/ABOUT THE MOD LOADER.txt

The loader is always modloader/release/version.dll (the released, tested one, packed the same way into every mod's
zip by modloader/release/loader_pack.py), never modloader/build's work in progress.

Run build.bat first.
    python package.py                       writes the zip
    python package.py --dll PATH            packs that trainer DLL instead of build/dt_internal.dll
                                            (to ship a released trainer while a newer one is in the works:
                                            1.1.1 is dist/dt_trainer_1.1.dll, the 1.1 trainer, with loader 1.7.1)
    python package.py --install             also copies the files into the game folder (close the game first)
    python package.py --install "D:\Games\Dirt Town"   ... into that folder

The game folder for --install, when none is given: %DIRT_TOWN_DIR%, then the folder this project sits in
(when it is <game>\mods\<this>), then Steam's own library list.
"""
import os, pathlib, re, shutil, sys, zipfile

VERSION = '1.2'
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / 'modloader' / 'release'))
import loader_pack
LOADER = loader_pack.LOADER
DLL = HERE / 'build' / 'dt_internal.dll'
if '--dll' in sys.argv:
    i = sys.argv.index('--dll')
    DLL = pathlib.Path(sys.argv[i + 1]).resolve()
    del sys.argv[i:i + 2]
FONTS = sorted((HERE / 'assets' / 'fonts').glob('*.ttf'))

README = '''Dirt Town Trainer, version {v}

An in-game menu for Dirt Town, drawn in the game's own paper-and-ink look: money, walking
and flying, vehicle power and brakes, hydraulics, teleports, a machine list,
a map with waypoints, weather and time of day, dirt bike and tow chains, an overlay and game speed.
Meant for single-player sites.

INSTALL
  Unzip into the Dirt Town game folder (Steam: right-click Dirt Town, Manage,
  Browse local files) so version.dll sits next to dirttown.exe. Start the game as usual.
  A note in the corner says "Trainer ready" once you are in.

USE
  Insert        open or close the menu
  Delete        switch everything off and put every changed value back to normal
  End           all other hotkeys off (End again: back on), so they never get in the way of the game's keys
  Game tab, Keys: every hotkey, each changeable. Click a key and press the new one;
  right-click puts its first key back, X leaves it without a key. "Use hotkeys" there
  switches them all off or on; the menu key always works.
  Every setting, key and the menu's place are kept between game starts.
  Each tab has a row of pages under it (Money: Balance, Earnings, Shop, Session ...). One page
  shows one thing, whole, so there is nothing to scroll. A red dot beside a page's name means
  something on it is switched on.

WHAT THE FILES DO
  version.dll               Dirt Town Mod Loader {lv}. The game loads it at start; it loads every
                            mods/<mod>/*.dll and lets mods replace the game's data files.
                            It writes mods/modloader.log. All of my Dirt Town mods (Heavy Haul,
                            Cedar Creek, this trainer) share this one loader. If Windows asks
                            whether to replace version.dll, choose Replace: the newest one works
                            for every mod.
  mods/trainer/loader       a copy of the same loader. At game start the loader checks every
                            mods/<mod>/loader/version.dll and puts the newest one in place, so an
                            older mod's version.dll can't hold back a newer one for long
                            (see mods/trainer/loader/ABOUT THE MOD LOADER.txt).
  mods/trainer/dt_trainer.dll   the trainer
  mods/trainer/assets/fonts     the fonts of its menu

  The loader {lv} also has its own keys, outside the trainer: F10 in a site opens its spawner
  sheet (mods/modloader.ini changes the key); L straps down loads on Heavy Haul's flatbed and lowboy.

  Settings are kept in %LOCALAPPDATA%\\DirtTownTrainer\\settings.ini.
  A log is written to %TEMP%\\dt_internal.log.

UNINSTALL
  Delete the mods/trainer folder. Delete version.dll too if no other mod needs it.

NOTES
  Built for Dirt Town 0.1.0, both Steam branches: public (32f1c090b71d) and the staging beta
  (9b728dc85f75). The trainer reads which one is running at start. If the game updates, the menu says "game version not supported"
  and the trainer leaves the game alone (nothing is changed, nothing can break your site)
  until a trainer update for the new version is out.
  Money tab, Shop: "Sell every machine at the station" puts the machines the game ships but
  never sells (excavator, dozer, loader, hauler, truck, hooklift, tipper, dirt bike, crusher,
  feeder) on the forward station's board. Nothing on disk is replaced; off, they leave the
  shop again and what you bought stays yours. The machines cut from the game (tractor,
  snowmobile, medium loader, bale trailer ...) join the list when another mod supplies their
  model files in mods/<mod>/override/machines/. This mod does not include those files.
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


def files():
    """the trainer's own files; the loader goes in through loader_pack.add_loader"""
    yield DLL, 'mods/trainer/dt_trainer.dll'
    for f in FONTS: yield f, 'mods/trainer/assets/fonts/' + f.name


def find_game():
    """The Dirt Town folder: the path after --install, %DIRT_TOWN_DIR%, this project's own place, or Steam's libraries."""
    args = sys.argv[sys.argv.index('--install') + 1:]
    tries = [pathlib.Path(a) for a in args if not a.startswith('-')]
    if os.environ.get('DIRT_TOWN_DIR'): tries.append(pathlib.Path(os.environ['DIRT_TOWN_DIR']))
    tries.append(HERE.parent.parent)
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r'Software\Valve\Steam') as k:
            steam = pathlib.Path(winreg.QueryValueEx(k, 'SteamPath')[0])
        libs = [steam]
        vdf = steam / 'steamapps' / 'libraryfolders.vdf'
        if vdf.exists():
            libs += [pathlib.Path(m.replace('\\\\', '\\')) for m in re.findall(r'"path"\s+"([^"]+)"', vdf.read_text(errors='ignore'))]
        tries += [lib / 'steamapps' / 'common' / 'Dirt Town' for lib in libs]
    except OSError:
        pass
    for t in tries:
        if (t / 'dirttown.exe').exists(): return t
    sys.exit('Dirt Town was not found: give its folder, python package.py --install "D:\\Games\\Dirt Town"')


def main():
    if not DLL.exists(): sys.exit(f'missing {DLL}: run build.bat first')
    if not LOADER.exists(): sys.exit(f'missing {LOADER}: the released mod loader (see modloader/release/loader_pack.py)')
    if len(FONTS) < 6: sys.exit('assets/fonts is incomplete')
    lv = loader_pack.version()
    texts = {'mods/trainer/README.txt': README.format(v=VERSION, lv=lv), 'mods/trainer/LICENSES.txt': LICENSES}
    dist = HERE / 'dist'; dist.mkdir(exist_ok=True)
    out = dist / f'DirtTownTrainer_{VERSION}.zip'
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        lv = loader_pack.add_loader(z, 'trainer')
        for src, name in files(): z.write(src, name)
        for name, text in texts.items(): z.writestr(name, text.replace('\n', '\r\n'))
    print(f'{out} ({out.stat().st_size // 1024} KB), trainer {DLL.name}, loader {lv}')
    for i in zipfile.ZipFile(out).infolist(): print(f'  {i.filename}  {i.file_size}')

    if '--install' in sys.argv:
        GAME = find_game()
        failed = []
        texts['mods/trainer/loader/ABOUT THE MOD LOADER.txt'] = loader_pack.ABOUT.read_text(encoding='utf-8')
        loader = [(LOADER, 'version.dll'), (LOADER, 'mods/trainer/loader/version.dll')]
        for src, name in loader + list(files()):
            dst = GAME / name
            dst.parent.mkdir(parents=True, exist_ok=True)
            try: shutil.copy2(src, dst)
            except OSError as e: failed.append(f'{name}: {e.strerror}')
        for name, text in texts.items(): (GAME / name).write_text(text.replace('\n', '\r\n'), newline='')
        if failed: sys.exit('NOT installed (close the game, then run this again):\n  ' + '\n  '.join(failed))
        print(f'installed into {GAME}')


if __name__ == '__main__':
    main()
