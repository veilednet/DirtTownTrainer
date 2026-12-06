"""Load build/dt_internal.dll into the running dirttown.exe.

    python inject.py          inject now (reloads if a build is already in)
    python inject.py --wait   wait for the game to start, then inject

A copy (build/loaded/dt_internal_<time>.dll) is injected so you can rebuild while one is loaded.
If a build is already loaded it is asked to unload first (builds that export RequestUnload);
older ones cannot be replaced: restart the game.
In game: Insert = menu.
"""
import ctypes as C, ctypes.wintypes as W, os, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
DLL = os.path.join(HERE, 'build', 'dt_internal.dll')

k32 = C.WinDLL('kernel32', use_last_error=True)
k32.OpenProcess.restype = W.HANDLE
k32.VirtualAllocEx.restype = C.c_void_p
k32.VirtualAllocEx.argtypes = [W.HANDLE, C.c_void_p, C.c_size_t, W.DWORD, W.DWORD]
k32.VirtualFreeEx.argtypes = [W.HANDLE, C.c_void_p, C.c_size_t, W.DWORD]
k32.WriteProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)]
k32.GetModuleHandleW.restype = W.HMODULE
k32.LoadLibraryExW.restype = C.c_void_p
k32.LoadLibraryExW.argtypes = [W.LPCWSTR, W.HANDLE, W.DWORD]
k32.FreeLibrary.argtypes = [C.c_void_p]
k32.GetProcAddress.restype = C.c_void_p
k32.GetProcAddress.argtypes = [C.c_void_p, C.c_char_p]
k32.CreateRemoteThread.restype = W.HANDLE
k32.CreateRemoteThread.argtypes = [W.HANDLE, C.c_void_p, C.c_size_t, C.c_void_p, C.c_void_p, W.DWORD, C.c_void_p]
k32.GetExitCodeThread.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]
psapi = C.WinDLL('psapi')


def game_pid():
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq dirttown.exe', '/FO', 'CSV', '/NH'],
                         capture_output=True, text=True).stdout
    return int(out.split(',')[1].strip('"')) if 'dirttown' in out.lower() else None


def loaded_modules(h):
    """[(name, base, path)] of the game's modules"""
    mods = (C.c_void_p * 2048)(); need = W.DWORD()
    psapi.EnumProcessModulesEx(h, mods, C.sizeof(mods), C.byref(need), 3)
    name = C.create_unicode_buffer(260); path = C.create_unicode_buffer(520); out = []
    for m in mods[:need.value // 8]:
        psapi.GetModuleBaseNameW(h, C.c_void_p(m), name, 260)
        psapi.GetModuleFileNameExW(h, C.c_void_p(m), path, 520)
        out.append((name.value, m, path.value))
    return out


def ours(h):
    return [m for m in loaded_modules(h) if m[0].lower().startswith(('dt_internal', 'dt_trainer'))]


def unload(h, mod):
    """call RequestUnload in the loaded copy; it unloads itself on the next frame"""
    name, base, path = mod
    local = k32.LoadLibraryExW(path, None, 0x1)        # DONT_RESOLVE_DLL_REFERENCES: map only
    fn = k32.GetProcAddress(local, b'RequestUnload') if local else None
    if not fn:
        if local: k32.FreeLibrary(local)
        return False
    remote = base + (fn - local)
    k32.FreeLibrary(local)
    th = k32.CreateRemoteThread(h, None, 0, remote, None, 0, None)
    if not th: return False
    k32.WaitForSingleObject(th, 5000)
    for _ in range(100):                                # unload runs on a frame, then frees 0.5 s later
        if not ours(h): return True
        time.sleep(0.1)
    return False


def main():
    if not os.path.exists(DLL): sys.exit('build\\dt_internal.dll missing: run build.bat first')
    pid = game_pid()
    if not pid and '--wait' in sys.argv:
        print('waiting for Dirt Town to start...')
        while not pid:
            time.sleep(1); pid = game_pid()
        time.sleep(8)                                   # let it bring up its window and renderer
    if not pid: sys.exit('Dirt Town is not running (python inject.py --wait injects when it starts)')
    h = k32.OpenProcess(0x1F0FFF, False, pid)
    if not h: sys.exit(f'cannot open the game (error {C.get_last_error()})')
    for mod in ours(h):
        if unload(h, mod): print(f'unloaded {mod[0]}')
        else: sys.exit(f'{mod[0]} is loaded and cannot be asked to unload; restart the game, then run this again')

    os.makedirs(os.path.join(HERE, 'build', 'loaded'), exist_ok=True)
    copy = os.path.join(HERE, 'build', 'loaded', f'dt_internal_{time.strftime("%H%M%S")}.dll')
    shutil.copy2(DLL, copy)
    path = C.create_unicode_buffer(copy)
    size = C.sizeof(path)
    mem = k32.VirtualAllocEx(h, None, size, 0x3000, 0x04)
    k32.WriteProcessMemory(h, mem, path, size, None)
    load = k32.GetProcAddress(k32.GetModuleHandleW('kernel32.dll'), b'LoadLibraryW')
    th = k32.CreateRemoteThread(h, None, 0, load, mem, 0, None)
    if not th: sys.exit(f'CreateRemoteThread failed (error {C.get_last_error()})')
    if k32.WaitForSingleObject(th, 10000) != 0:        # still loading: the path must stay, and it is not in yet
        sys.exit('the game did not finish loading the trainer in 10 s; check %TEMP%\\dt_internal.log, then try again')
    code = W.DWORD(); k32.GetExitCodeThread(th, C.byref(code))
    k32.VirtualFreeEx(h, mem, 0, 0x8000)
    if not code.value: sys.exit('LoadLibrary failed inside the game; see %TEMP%\\dt_internal.log')
    print(f'injected {os.path.basename(copy)} into pid {pid}. In game: Insert = menu.')
    print('log: ' + os.path.join(os.environ['TEMP'], 'dt_internal.log'))


if __name__ == '__main__':
    main()
