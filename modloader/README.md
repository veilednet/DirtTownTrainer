# Dirt Town Mod Loader

The loader ships with the trainer as `version.dll`. It is a small, standalone mod loader for Dirt Town, and any mod can use it, not just the trainer.

## How it gets loaded

`dirttown.exe` imports `version.dll`. Windows looks for a DLL in the program's own folder before `System32`, so a `version.dll` placed next to the game is loaded instead. The loader then:

1. loads the real `C:\Windows\System32\version.dll` and forwards all 17 of its functions to it (`src/version.def`), so nothing that uses them notices a difference;
2. sets up overrides, installs sites and loads code mods, as described below;
3. writes `mods\modloader.log`.

The loader imports nothing but `KERNEL32`, and is built with the static runtime.

## What a mod can contain

```
Dirt Town\mods\<your mod>\
├── *.dll                          code mods: each is loaded with LoadLibrary at startup
├── override\<path inside data>    replaces the game's packed data file at that path
└── sites\<site>\<site>.toml       a site, copied into every player profile
```

### Code mods: `mods\<mod>\*.dll`

Every DLL directly inside a mod's folder is loaded at game start, in alphabetical order of path, on a thread of the loader's own after the game's own DLLs are in. Nothing else needs to be set up: put your setup work in `DllMain` (keep it light) or in a thread you start from there. Sub-folders are not scanned, so helper DLLs can go in a sub-folder.

### Data overrides: `mods\<mod>\override\...`

Every data file the game reads passes through one internal function, `ReadFile(const std::string& path, ...)`. The loader finds it by its byte signature, not a fixed address, and hooks it. When a mod has a file at the same relative path, the game is given that file's full path instead, and the game's own reader loads it.

```
mods\mymod\override\props.toml                → replaces data\props.toml
mods\mymod\override\machines\tractor\...      → adds or replaces machine files
```

If several mods override the same file, the mod whose folder name comes last alphabetically wins (`zz_mymod` beats `mymod`). The log shows which one. Every data path the game asks for is logged once, which helps you find the names to override.

If the signature isn't found (the game updated in a way that moved the reader), overrides are switched off and the log says so. Code mods still load.

### Sites: `mods\<mod>\sites\<site>\`

Sites are copied into `%APPDATA%\Dirt Town\<player id>\sites\<site>\` for every player profile. A copy happens when the site is missing there or the mod's copy is newer. Start the game once before installing, so that the profile folder exists.

## The log

`mods\modloader.log` is written fresh at every start. It lists:

- the loader version and the game folder;
- each mod and how many overrides it has;
- each code mod: `code mod loaded: ...` or `code mod FAILED to load (error N): ...`;
- each override as it is served, and each data file read for the first time.

## Building

```powershell
.\modloader\build.bat      # -> modloader\build\version.dll
```

You need Visual Studio 2022+ with the C++ workload. The script finds it automatically. All the code is in [`src/loader.cpp`](src/loader.cpp), and the export list is in [`src/version.def`](src/version.def).

## Version

This is **Dirt Town Mod Loader 1.2**, and the version is printed on the first line of the log. If two mods each bring a `version.dll`, keep the newer one: every version loads every mod.
