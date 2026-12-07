"""The one loader, packed the same way into every mod's zip (used by each mod's package.py).

    version.dll                               next to dirttown.exe: the loader itself
    mods/<mod>/loader/version.dll             the same file: a newer loader (1.6+) found here replaces an older
                                              version.dll at the next start of the game (loader.cpp UpdateSelf)
    mods/<mod>/loader/ABOUT THE MOD LOADER.txt

Always this folder's version.dll (the released, tested build), never build/version.dll (work in progress).
Bump the loader's version (src/loader.cpp LOADER_VERSION and src/version.rc) before releasing a changed one,
copy it here, then rebuild every mod's zip so all of them carry it.
"""
import pathlib, re

HERE = pathlib.Path(__file__).resolve().parent
LOADER = HERE / 'version.dll'
ABOUT = HERE / 'MOD_LOADER.txt'


def version(path=LOADER):
    """the loader's version from its mark, '1.6.0'; '' for a loader older than 1.6"""
    m = re.search(rb'DT-MOD-LOADER-VERSION=(\d+\.\d+\.\d+);', path.read_bytes())
    return m.group(1).decode() if m else ''


def add_loader(z, mod):
    """write the loader into an open zipfile.ZipFile for mods/<mod>; returns its version"""
    if not LOADER.exists():
        raise SystemExit(f'missing {LOADER}: build the mod loader, test it, copy build/version.dll there')
    v = version()
    if not v:
        raise SystemExit(f'{LOADER} has no version mark: it is older than 1.6, rebuild it')
    z.write(LOADER, 'version.dll')
    z.write(LOADER, f'mods/{mod}/loader/version.dll')
    z.writestr(f'mods/{mod}/loader/ABOUT THE MOD LOADER.txt', ABOUT.read_text(encoding='utf-8').replace('\n', '\r\n'))
    return v
